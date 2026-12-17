#include "GarageShare.h"

#include "core/protocol/CustomerMessages.h"
#include "game/customers/CarControls.h"
#include "game/customers/CustomerActors.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/PlayerActions.h"
#include "GarageParts.h"

#include <algorithm>
#include <format>
#include <map>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "garage";
constexpr const char* k_lift_click = "/Game/Blueprints/Buildings/Toilets/CarLift_BP.CarLift_BP_C:SimpleInteraction";
constexpr const char* k_lift_usable = "/Game/Blueprints/Buildings/Toilets/CarLift_BP.CarLift_BP_C:CanBeInteractable";
constexpr std::size_t k_max_presses = 4;

struct LiftSeat
{
    core::NetId lift{core::k_no_entity};
    bool up{};
};

std::map<UObject*, LiftSeat> cars_on_lifts(const EntityRegistry& entities)
{
    std::map<UObject*, LiftSeat> out;
    for (UObject* lift : car_lifts())
    {
        if (UObject* car = lift_car(lift))
        {
            out[car] = LiftSeat{entities.id_of(lift), lift_up(lift).value_or(false)};
        }
    }
    return out;
}

} // namespace

void GarageShare::install(HookRegistry& hooks)
{
    // A client's lift has no car of its own, so its button would do nothing; the host's lift is pressed.
    hooks.block(k_lift_click, k_system, [this](HookCall& call) {
        return on_press(call.self(), call.get<UObject*>("UPrimitiveComponent").value_or(nullptr));
    });
    // The lift's own checks fail here (no customer of this game is at it); the host checks the press.
    hooks.post(k_lift_usable, k_system, [this](HookCall& call) {
        if (can_press(call.self(), call.get<UObject*>("UPrimitiveComponent").value_or(nullptr)))
        {
            call.set_return(true);
        }
    });
    m_stats.install(hooks);
    m_actions.handle(core::k_action_garage_fix,
                     [this](core::PlayerId from, core::NetId vehicle, std::span<const std::uint8_t> args) {
                         if (!m_running || m_role != core::Role::Host || args.size() != 2 || args[1] > 1)
                         {
                             return core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
                         }
                         return on_fix(from, vehicle, args[0], args[1] == 1);
                     });
    m_actions.handle(core::k_action_garage_busy,
                     [this](core::PlayerId from, core::NetId vehicle, std::span<const std::uint8_t> args) {
                         if (!m_running || m_role != core::Role::Host || args.size() != 1)
                         {
                             return core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
                         }
                         return on_busy(from, vehicle, args[0]);
                     });
    m_actions.handle(core::k_action_garage_lift,
                     [this](core::PlayerId from, core::NetId lift, std::span<const std::uint8_t> args) {
                         if (!m_running || m_role != core::Role::Host || args.size() != 1 || args[0] > 1)
                         {
                             return core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
                         }
                         return on_lift(from, lift, args[0]);
                     });
}

void GarageShare::routes(SyncRouter& router)
{
    router.on<core::GarageCarMsg>([this](SyncContext&, core::PlayerId, const core::GarageCarMsg& m) {
        if (m_running)
        {
            m_client.on_msg(m);
            m_poll.reset();
        }
    });
    router.on<core::GarageCarGoneMsg>([this](SyncContext&, core::PlayerId, const core::GarageCarGoneMsg& m) {
        if (m_running)
        {
            m_client.on_gone(m.vehicle);
            m_shown.erase(m.vehicle);
        }
    });
}

void GarageShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_running = true;
    m_stats.start(m_role == core::Role::Host);
}

void GarageShare::stop()
{
    // Lifts this client raised for the host go back down, and give back the host's cars.
    for (const auto& [id, up] : m_lifts_up)
    {
        UObject* lift = m_entities && up ? m_entities->actor(id) : nullptr;
        if (lift && live_actor(lift))
        {
            move_lift(lift, false);
        }
    }
    lock_parts({});
    for (const auto& [id, vehicle] : m_seated)
    {
        UObject* lift = m_entities ? m_entities->actor(id) : nullptr;
        if (lift && live_actor(lift))
        {
            set_lift_car(lift, nullptr);
        }
    }
    m_running = false;
    m_entities = nullptr;
    m_host.clear();
    m_client.clear();
    m_shown.clear();
    m_presses.clear();
    m_lifts_up.clear();
    m_seated.clear();
    m_mismatch_logged.clear();
    m_parts_logged.clear();
    m_lifts_down.clear();
    m_fixers.clear();
    m_stats.stop();
    m_screens.clear();
    m_restored.clear();
    m_fixing_car = core::k_no_entity;
    m_fixing_part = core::k_no_part;
    m_poll.reset();
    m_idle_poll.reset();
    m_idle = false;
    m_garage_bp = FWeakObjectPtr{};
    m_find_garage.reset();
    m_outline_logged = false;
}

std::string GarageShare::dump() const
{
    if (m_host.size() == 0 && m_client.size() == 0)
    {
        return {};
    }
    return std::format("garage: {} repair cars sent, {} from the host", m_host.size(), m_client.size());
}

void GarageShare::update(RC::Unreal::UWorld*, UObject* pawn, double now)
{
    if (pawn != m_pawn.Get())
    {
        m_pawn = FWeakObjectPtr(pawn);
    }
    if (!m_garage_bp.Get() && m_find_garage.due(now))
    {
        std::vector<UObject*> found;
        find_all_of(STR("Garage_BP_C"), found);
        auto it = std::find_if(found.begin(), found.end(), [](UObject* g) { return live_actor(g); });
        m_garage_bp = FWeakObjectPtr(it != found.end() ? *it : nullptr);
    }
    if (keep_parts_outlined(m_garage_bp.Get()) > 0 && !m_outline_logged)
    {
        m_outline_logged = true;
        log_info(k_system, "a broken part lost its outline while the highlight key is held; put back (logged once)");
    }
}

void GarageShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    send_presses(ctx);
    m_stats.tick();
    if (!m_poll.due(ctx.now))
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        if (!m_idle || !m_idle_poll.waiting(ctx.now))
        {
            m_idle_poll.wait(ctx.now);
            poll(ctx);
        }
    }
    else if (ctx.suppressed && m_customers.showing_replicas())
    {
        apply(ctx);
        seat_cars(ctx);
        apply_lifts(ctx);
        m_screens.update(ctx.entities, m_client, m_customers);
    }
}

void GarageShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    for (const auto& msg : m_host.snapshot())
    {
        ctx.out.to_player(id, msg);
    }
}

void GarageShare::on_left(SyncContext&, core::PlayerId id)
{
    m_fixers.drop_player(id);
    m_stats.drop_player(id);
}

UObject* GarageShare::repair_car(core::NetId vehicle) const
{
    if (m_role != core::Role::Host)
    {
        return m_customers.replica_vehicle(vehicle);
    }
    for (const auto& [id, car] : m_customers.host_cars())
    {
        if (id == vehicle)
        {
            return car;
        }
    }
    return nullptr;
}

void GarageShare::poll(SyncContext& ctx)
{
    const auto seats = cars_on_lifts(ctx.entities);
    const auto mine = parts_in_minigames();
    std::vector<UObject*> lock;
    std::set<core::NetId> live;
    m_fixing_car = core::k_no_entity;
    m_fixing_part = core::k_no_part;
    for (const auto& [id, car] : m_customers.host_cars())
    {
        const auto seat = seats.find(car);
        if (seat == seats.end() && vehicle_setup(car) != core::k_vehicle_setup_repair)
        {
            continue;
        }
        live.insert(id);
        core::GarageCar state;
        const auto parts = car_parts(car);
        state.parts = part_states(parts);
        std::set<std::size_t> busy = m_fixers.parts(id);
        for (const std::size_t i : busy)
        {
            if (i < parts.size() && parts[i] && std::find(mine.begin(), mine.end(), parts[i]) == mine.end())
            {
                lock.push_back(parts[i]);
            }
        }
        for (std::size_t i = 0; i < parts.size(); ++i)
        {
            if (parts[i] && std::find(mine.begin(), mine.end(), parts[i]) != mine.end())
            {
                busy.insert(i);
                m_fixing_car = id;
                m_fixing_part = static_cast<std::uint8_t>(i);
            }
        }
        core::mark_busy(state.parts, busy);
        if (seat != seats.end() && seat->second.lift != core::k_no_entity)
        {
            state.lift = seat->second.lift;
            state.flags |= core::k_garage_on_lift | (seat->second.up ? core::k_garage_lifted : 0);
        }
        if (read_bool_property(car, L"bVehicleWasFixed").value_or(false))
        {
            state.flags |= core::k_garage_fixed;
        }
        if (auto msg = m_host.observe(id, state))
        {
            log_info(k_system, std::format("repair car {}: {}", id, core::garage_car_text(state)));
            ctx.out.broadcast(std::move(*msg));
        }
    }
    for (const core::NetId gone : m_host.keep_only(live))
    {
        m_fixers.drop_vehicle(gone);
        m_stats.forget(gone);
        ctx.out.broadcast(core::GarageCarGoneMsg{gone});
    }
    lock_parts(lock);
    m_restored.update(ctx.entities, m_pawn.Get(), ctx.now);
    m_idle = live.empty() && seats.empty() && mine.empty();
}

core::ActionReply GarageShare::on_busy(core::PlayerId from, core::NetId vehicle, std::uint8_t part)
{
    if (part != core::k_no_part)
    {
        UObject* car = nullptr;
        for (const auto& [id, actor] : m_customers.host_cars())
        {
            car = id == vehicle ? actor : car;
        }
        if (!car || part >= car_parts(car).size())
        {
            return core::ActionReply{core::ActionStatus::Denied, {}, {}};
        }
    }
    if (m_fixers.set(from, vehicle, part))
    {
        log_info(k_system,
                 part == core::k_no_part
                     ? std::format("player {} stopped repairing car {}", from, vehicle)
                     : std::format("player {} is repairing part {} of car {}; locked here", from, part, vehicle));
        m_poll.reset();
    }
    return core::ActionReply{};
}

void GarageShare::lock_parts(const std::vector<UObject*>& parts)
{
    for (const auto& weak : m_locked)
    {
        UObject* part = weak.Get();
        if (part && std::find(parts.begin(), parts.end(), part) == parts.end())
        {
            set_part_clickable(part, true);
            log_info(k_system, std::format("{} can be repaired here again", narrow(part->GetName())));
        }
    }
    std::vector<FWeakObjectPtr> locked;
    for (UObject* part : parts)
    {
        // Every poll: the game's interact mode turns collision back on.
        set_part_clickable(part, false);
        const bool known =
            std::any_of(m_locked.begin(), m_locked.end(), [&](const auto& w) { return w.Get() == part; });
        if (!known)
        {
            log_info(k_system,
                     std::format("another player is repairing {}; it can't be clicked here", narrow(part->GetName())));
        }
        locked.emplace_back(part);
    }
    m_locked = std::move(locked);
}

core::ActionReply GarageShare::on_fix(core::PlayerId from, core::NetId vehicle, std::size_t part, bool success)
{
    UObject* car = nullptr;
    for (const auto& [id, actor] : m_customers.host_cars())
    {
        if (id == vehicle)
        {
            car = actor;
        }
    }
    const auto parts = car_parts(car);
    if (!car || part >= parts.size() || !parts[part])
    {
        log_warn(k_system, std::format("player {} fixed part {} of car {}, which isn't a part here; refused", from,
                                       part, vehicle));
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    if (!read_bool_property(parts[part], L"bIsBroken").value_or(false))
    {
        log_info(k_system, std::format("player {} fixed part {} of car {}, already fixed here", from, part, vehicle));
        return core::ActionReply{};
    }
    // The last fix ends the job inside this call, so who made it is known first.
    m_stats.fixed(vehicle, part, from);
    if (!set_part_broken(parts[part], false, success))
    {
        log_warn(k_system, std::format("player {} fixed part {} ({}) of car {}; UpdateVehiclePart didn't fix it here",
                                       from, part, narrow(parts[part]->GetName()), vehicle));
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    log_info(k_system,
             std::format("player {} {} part {} ({}) of car {}; done here too", from,
                         success ? "fixed" : "failed the fix of", part, narrow(parts[part]->GetName()), vehicle));
    m_poll.reset();
    return core::ActionReply{};
}

core::EntityHandle GarageShare::key_of(core::NetId vehicle, UObject* actor)
{
    Shown& shown = m_shown[vehicle];
    if (shown.key == 0 || shown.actor.Get() != actor)
    {
        shown = Shown{FWeakObjectPtr(actor), m_next_key++};
    }
    return shown.key;
}

void GarageShare::apply(SyncContext& ctx)
{
    const auto mine = parts_in_minigames();
    std::vector<UObject*> lock;
    core::NetId fixing_car = core::k_no_entity;
    std::uint8_t fixing_part = core::k_no_part;
    for (const core::NetId id : m_client.vehicles())
    {
        UObject* car = m_customers.replica_vehicle(id);
        if (!car)
        {
            continue; // set once the replica spawns
        }
        const auto parts = car_parts(car);
        const auto busy = m_client.busy(id);
        for (std::size_t i = 0; i < parts.size(); ++i)
        {
            if (parts[i] && std::find(mine.begin(), mine.end(), parts[i]) != mine.end())
            {
                fixing_car = id;
                fixing_part = static_cast<std::uint8_t>(i);
            }
            else if (parts[i] && busy.contains(i))
            {
                lock.push_back(parts[i]);
            }
        }
        const auto local = part_states(parts);
        const auto plan = m_client.plan(id, key_of(id, car), local);
        if (m_parts_logged.insert(id).second)
        {
            log_info(k_system, std::format("host car {}: its replica here has {}; the host's {}; {} to set", id,
                                           core::garage_car_text(core::GarageCar{core::k_no_entity, 0, local}),
                                           core::garage_car_text(*m_client.host(id)), plan.set.size()));
        }
        if (plan.size_mismatch && m_mismatch_logged.insert(id).second)
        {
            log_warn(k_system, std::format("host car {} has {} parts, its replica here {}; only the first ones match",
                                           id, m_client.host(id)->parts.size(), parts.size()));
        }
        int set = 0;
        int failed = 0;
        for (const auto& s : plan.set)
        {
            set_part_state(parts[s.part], s.state) ? ++set : ++failed;
        }
        // Which parts can be clicked is decided when the car enters interact mode, from bNeedsFixing.
        if (set > 0 && interact_mode(car).value_or(false))
        {
            set_interact_mode(car, true);
        }
        if (set + failed > 0)
        {
            const std::string text = std::format("host car {}: set {} part(s) to the host's ({}){}", id, set,
                                                 core::garage_car_text(*m_client.host(id)),
                                                 failed ? std::format(", {} could not be set", failed) : "");
            failed ? log_warn(k_system, text) : log_info(k_system, text);
        }
        for (const std::size_t part : plan.report)
        {
            const bool success = !replacement_failed(parts[part]);
            log_info(k_system, std::format("{} part {} ({}) of host car {} here; asking the host",
                                           success ? "fixed" : "failed the fix of", part,
                                           parts[part] ? narrow(parts[part]->GetName()) : "?", id));
            report(ctx, id, part, success);
        }
    }
    lock_parts(lock);
    if (fixing_car != m_fixing_car || fixing_part != m_fixing_part)
    {
        // Leaving a part is sent for the car it was on.
        send_busy(ctx, fixing_car != core::k_no_entity ? fixing_car : m_fixing_car, fixing_part);
        m_fixing_car = fixing_car;
        m_fixing_part = fixing_part;
    }
}

void GarageShare::send_busy(SyncContext& ctx, core::NetId vehicle, std::uint8_t part)
{
    log_info(k_system, part == core::k_no_part
                           ? std::format("stopped repairing host car {}; telling the host", vehicle)
                           : std::format("repairing part {} of host car {}; telling the host", part, vehicle));
    m_actions.request(ctx, core::k_action_garage_busy, vehicle, {part}, [this, vehicle](const core::ActionOutcome& o) {
        if (m_running && o.status != core::ActionStatus::Accepted)
        {
            log_warn(k_system, std::format("the host did not take this player's repair of car {} (status {})", vehicle,
                                           static_cast<int>(o.status)));
        }
    });
}

void GarageShare::report(SyncContext& ctx, core::NetId vehicle, std::size_t part, bool success)
{
    m_actions.request(ctx, core::k_action_garage_fix, vehicle,
                      {static_cast<std::uint8_t>(part), static_cast<std::uint8_t>(success ? 1 : 0)},
                      [this, vehicle, part](const core::ActionOutcome& o) {
                          if (!m_running)
                          {
                              return;
                          }
                          const bool ok = o.status == core::ActionStatus::Accepted;
                          m_client.report_done(vehicle, part, ok);
                          if (!ok)
                          {
                              log_warn(k_system, std::format("the host did not fix part {} of car {} (status {}); "
                                                             "it goes back to broken here",
                                                             part, vehicle, static_cast<int>(o.status)));
                          }
                      });
}

core::ActionReply GarageShare::on_lift(core::PlayerId from, core::NetId lift_id, int button)
{
    UObject* lift = m_entities ? m_entities->actor(lift_id) : nullptr;
    if (!lift || !is_a(lift, STR("CarLift")))
    {
        log_warn(k_system,
                 std::format("player {} pressed lift {}, which isn't a car lift here; refused", from, lift_id));
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    const bool was_up = lift_up(lift).value_or(false);
    if (!press_lift(lift, m_pawn.Get(), button))
    {
        log_warn(k_system,
                 std::format("player {} pressed {}; SimpleInteraction failed here", from, narrow(lift->GetName())));
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    log_info(k_system,
             std::format("player {} pressed button {} of {} (car {}, {}); pressed here", from, button,
                         narrow(lift->GetName()), lift_car(lift) ? "on it" : "none", was_up ? "was up" : "was down"));
    m_poll.reset();
    return core::ActionReply{};
}

bool GarageShare::on_press(UObject* lift, UObject* component)
{
    if (!m_running || m_role != core::Role::Client || !m_entities)
    {
        return false;
    }
    const auto button = lift_button_index(lift, component);
    const core::NetId id = m_entities->id_of(lift);
    if (!button || id == core::k_no_entity)
    {
        return false;
    }
    if (m_presses.size() < k_max_presses)
    {
        m_presses.push_back(Press{id, static_cast<std::uint8_t>(*button)});
    }
    return true;
}

void GarageShare::send_presses(SyncContext& ctx)
{
    for (const Press& p : m_presses)
    {
        log_info(k_system, std::format("pressed button {} of lift {}; asking the host", p.button, p.lift));
        m_actions.request(ctx, core::k_action_garage_lift, p.lift, {p.button}, [this, lift = p.lift](auto& o) {
            if (m_running && o.status != core::ActionStatus::Accepted)
            {
                log_warn(k_system,
                         std::format("the host did not press lift {} (status {})", lift, static_cast<int>(o.status)));
            }
        });
    }
    m_presses.clear();
}

bool GarageShare::can_press(UObject* lift, UObject* component) const
{
    if (!m_running || m_role != core::Role::Client || !m_entities || !lift_button_index(lift, component))
    {
        return false;
    }
    return m_seated.contains(m_entities->id_of(lift));
}

void GarageShare::seat_cars(SyncContext& ctx)
{
    std::map<core::NetId, core::NetId> wanted;
    for (const core::NetId id : m_client.vehicles())
    {
        const core::GarageCar* car = m_client.host(id);
        if (car && (car->flags & core::k_garage_on_lift) && m_customers.replica_vehicle(id))
        {
            wanted[car->lift] = id;
        }
    }
    for (const auto& [lift_id, vehicle] : m_seated)
    {
        wanted.try_emplace(lift_id, core::k_no_entity);
    }
    // The game's lift needs its car to take presses and to outline the broken parts.
    for (const auto& [lift_id, vehicle] : wanted)
    {
        UObject* lift = ctx.entities.actor(lift_id);
        UObject* car = vehicle != core::k_no_entity ? m_customers.replica_vehicle(vehicle) : nullptr;
        if (!lift || lift_car(lift) == car)
        {
            continue;
        }
        const bool ok = set_lift_car(lift, car);
        log_info(k_system,
                 car ? std::format("host car {} is on lift {} here{}", vehicle, lift_id, ok ? "" : "; couldn't set it")
                     : std::format("lift {} is empty here", lift_id));
    }
    std::erase_if(wanted, [](const auto& e) { return e.second == core::k_no_entity; });
    m_seated = std::move(wanted);
}

void GarageShare::apply_lifts(SyncContext& ctx)
{
    std::map<core::NetId, bool> wanted;
    for (const core::NetId id : m_client.vehicles())
    {
        const core::GarageCar* car = m_client.host(id);
        if (car && (car->flags & core::k_garage_on_lift))
        {
            wanted[car->lift] = wanted[car->lift] || (car->flags & core::k_garage_lifted) != 0;
        }
    }
    for (const auto& [id, up] : m_lifts_up)
    {
        wanted.try_emplace(id, false);
    }
    for (const auto& [id, up] : wanted)
    {
        if (!up && !m_lifts_up.contains(id))
        {
            m_lifts_down.insert(id);
        }
        const auto shown = m_lifts_up.find(id);
        if ((shown == m_lifts_up.end() && !up) || (shown != m_lifts_up.end() && shown->second == up))
        {
            continue;
        }
        UObject* lift = ctx.entities.actor(id);
        if (!lift)
        {
            continue;
        }
        const bool ok = move_lift(lift, up);
        log_info(k_system, std::format("host lift {} went {}; {}", id, up ? "up" : "down",
                                       ok ? "moved the lift here" : "couldn't run its MoveLift here"));
        // A job starts with the lift going up; one already up when this player joined has had its countdown.
        if (up && m_lifts_down.erase(id) > 0)
        {
            log_info(k_system, play_countdown(lift, m_pawn.Get())
                                   ? std::format("lift {}: the job's countdown shown here", id)
                                   : std::format("lift {}: couldn't show the job's countdown here", id));
        }
        m_lifts_up[id] = up;
    }
    std::erase_if(m_lifts_up, [](const auto& e) { return !e.second; });
}

} // namespace gsscoop::game
