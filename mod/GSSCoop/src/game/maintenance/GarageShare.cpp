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

} // namespace gsscoop::game
