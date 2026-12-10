#include "GarageShare.h"

#include "core/protocol/CustomerMessages.h"
#include "game/customers/CarControls.h"
#include "game/customers/CustomerActors.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"
#include "GarageParts.h"

#include <format>
#include <map>
#include <Unreal/UObject.hpp>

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
    m_actions.handle(core::k_action_garage_fix,
                     [this](core::PlayerId from, core::NetId vehicle, std::span<const std::uint8_t> args) {
                         if (!m_running || m_role != core::Role::Host || args.size() != 2 || args[1] > 1)
                         {
                             return core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
                         }
                         return on_fix(from, vehicle, args[0], args[1] == 1);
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
    m_poll.reset();
}

std::string GarageShare::dump() const
{
    if (m_host.size() == 0 && m_client.size() == 0)
    {
        return {};
    }
    return std::format("garage: {} repair cars sent, {} from the host", m_host.size(), m_client.size());
}

void GarageShare::update(RC::Unreal::UWorld*, UObject* pawn, double)
{
    if (pawn != m_pawn.Get())
    {
        m_pawn = FWeakObjectPtr(pawn);
    }
}

void GarageShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    send_presses(ctx);
    if (!m_poll.due(ctx.now))
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        poll(ctx);
    }
    else if (ctx.suppressed && m_customers.showing_replicas())
    {
        apply(ctx);
        seat_cars(ctx);
        apply_lifts(ctx);
    }
}

void GarageShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    for (const auto& msg : m_host.snapshot())
    {
        ctx.out.to_player(id, msg);
    }
}

void GarageShare::poll(SyncContext& ctx)
{
    const auto seats = cars_on_lifts(ctx.entities);
    std::set<core::NetId> live;
    for (const auto& [id, car] : m_customers.host_cars())
    {
        const auto seat = seats.find(car);
        if (seat == seats.end() && vehicle_setup(car) != core::k_vehicle_setup_repair)
        {
            continue;
        }
        live.insert(id);
        core::GarageCar state;
        state.parts = part_states(car_parts(car));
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
        ctx.out.broadcast(core::GarageCarGoneMsg{gone});
    }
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
    for (const core::NetId id : m_client.vehicles())
    {
        UObject* car = m_customers.replica_vehicle(id);
        if (!car)
        {
            continue; // set once the replica spawns
        }
        const auto parts = car_parts(car);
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
        m_lifts_up[id] = up;
    }
    std::erase_if(m_lifts_up, [](const auto& e) { return !e.second; });
}

} // namespace gsscoop::game
