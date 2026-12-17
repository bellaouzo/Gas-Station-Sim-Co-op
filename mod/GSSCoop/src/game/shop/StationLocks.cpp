#include "StationLocks.h"

#include "core/DumpText.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/maintenance/CarWashParts.h"
#include "game/shop/checkout/StationUse.h"
#include "game/vehicles/PlayerVehicles.h"

#include <format>
#include <string>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "locks";
constexpr auto k_cat = core::LogCat::Locks;
const Prop<bool> k_minigame_active{L"bMinigameActive"}; // ACashShop
constexpr const char* k_interact_key =
    "/Game/Blueprints/PlayerCharacter_BP.PlayerCharacter_BP_C:InpActEvt_Interaction_F_K2Node_InputActionEvent_17";

} // namespace

void StationLocks::dump_state(std::vector<std::string>& out, double) const
{
    out.push_back(std::format("locks: {} held, this player {} using [{}]", m_locks.held().size(), m_local,
                              core::id_list(m_using)));
    for (const auto& [station, holder] : m_locks.held())
    {
        out.push_back(std::format("lock: station {} held by player {}", station, holder));
    }
}

void StationLocks::install(HookRegistry& hooks)
{
    // Both are Blueprint functions, so the skip lands before the register minigame or the nozzle starts.
    for (const char* path :
         {"/Game/Blueprints/Buildings/CashShop_BP.CashShop_BP_C:SimpleInteraction",
          "/Game/Blueprints/Buildings/FuelStation/FuelStation_Bp.FuelStation_Bp_C:SimpleInteraction"})
    {
        hooks.block(path, k_system, [this](HookCall& call) { return blocks(call.self()); });
    }
    // The car wash pistol is taken from its station (hypothesis: the station's click); the pistol's own pick
    // up is hooked too, and a pistol taken anyway is put down once the host says another player holds it.
    hooks.block("/Game/Blueprints/Buildings/Toilets/CarWashStation_BP.CarWashStation_BP_C:SimpleInteraction", k_system,
                [this](HookCall& call) { return blocks(call.self()); });
    hooks.block("/Script/GSS2.CarWashPistol:PickUpByPawn", k_system,
                [this](HookCall& call) { return blocks_pistol(call.self()); });
    // PossesPlayerVehicle is a native called straight from this event's bytecode, so the key press is skipped.
    // A player who gets in anyway (the target read missed it, or a race) is put out once the host answers.
    hooks.block(k_interact_key, k_system, [this](HookCall& call) { return blocks_vehicle(call.self()); });
}

void StationLocks::routes(SyncRouter& router)
{
    router.on<core::LockClaimMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::LockClaimMsg& m) { on_claim(ctx, from, m.station); });
    router.on<core::LockReleaseMsg>([this](SyncContext& ctx, core::PlayerId from, const core::LockReleaseMsg& m) {
        on_release(ctx, from, m.station);
    });
    router.on<core::LockStateMsg>([this](SyncContext&, core::PlayerId, const core::LockStateMsg& m) { on_state(m); });
}

void StationLocks::start(SyncContext& ctx)
{
    m_role = ctx.role;
    m_running = true;
    m_local = core::k_no_player;
    m_locks.clear();
    m_using.clear();
    m_block_logged.clear();
    m_poll.reset();
    m_poll_now = false;
}

void StationLocks::stop()
{
    m_running = false;
    m_entities = nullptr;
    m_locks.clear();
    m_using.clear();
}

StationLocks::Kind StationLocks::kind_of(UObject* obj)
{
    if (!m_register_class)
    {
        m_register_class = find_object_as<UClass>(STR("/Script/GSS2.CashShop"));
        m_pump_class = find_object_as<UClass>(STR("/Script/GSS2.FuelStation"));
        m_wash_class = find_object_as<UClass>(STR("/Script/GSS2.CarWashStation"));
        m_vehicle_class = find_object_as<UClass>(STR("/Script/GSS2.PlayerVehicle"));
    }
    if (m_register_class && obj->IsA(m_register_class))
    {
        return Kind::Register;
    }
    if (m_pump_class && obj->IsA(m_pump_class))
    {
        return Kind::Pump;
    }
    if (m_wash_class && obj->IsA(m_wash_class))
    {
        return Kind::Wash;
    }
    if (m_vehicle_class && obj->IsA(m_vehicle_class))
    {
        return Kind::Vehicle;
    }
    return Kind::None;
}

bool StationLocks::in_use(UObject* obj, Kind kind)
{
    if (kind == Kind::Register)
    {
        return k_minigame_active.get(obj).value_or(false);
    }
    if (kind == Kind::Wash)
    {
        return pistol_held(station_pistol(obj));
    }
    if (kind == Kind::Vehicle)
    {
        return driven_here(obj);
    }
    // The station BP's PistolInUse stays false while the nozzle is held; the nozzle actor knows its user.
    return nozzle_user(obj) != nullptr;
}

bool StationLocks::blocks(UObject* station)
{
    if (!m_running || !m_entities || !station)
    {
        return false;
    }
    const core::NetId id = m_entities->id_of(station);
    if (id == core::k_no_entity || !m_locks.blocked_for(id, m_local))
    {
        // The click goes through, so this player may be using the station by the next tick.
        m_poll_now = m_poll_now || id != core::k_no_entity;
        return false;
    }
    trace(k_cat, k_system, "blocked station {}: player {} holds it", id, m_locks.holder(id));
    if (m_block_logged.insert(id).second)
    {
        log_info(k_system, std::format("{} is in use by player {}", narrow(station->GetName()), m_locks.holder(id)));
    }
    return true;
}

bool StationLocks::blocks_pistol(UObject* pistol)
{
    UObject* station = pistol ? pistol_station(pistol) : nullptr;
    return station && blocks(station);
}

bool StationLocks::blocks_vehicle(UObject* character)
{
    if (!m_running || !m_entities || !character)
    {
        return false;
    }
    UObject* controller = actor_field(character, STR("Controller"));
    // The bytecode reads both before it possesses; which one picks the vehicle isn't known.
    for (UObject* target : {actor_field(character, STR("DisplayedActor")),
                            controller ? actor_field(controller, STR("PlayerOverlapActor")) : nullptr})
    {
        if (target && kind_of(target) == Kind::Vehicle && blocks(target))
        {
            return true;
        }
    }
    return false;
}

bool StationLocks::claim_local(SyncContext& ctx, core::NetId id)
{
    if (m_role == core::Role::Client)
    {
        trace(k_cat, k_system, "started using station {}; claim sent to the host", id);
        ctx.out.to_host(core::LockClaimMsg{id});
        return true;
    }
    const bool had = m_locks.holder(id) == m_local;
    if (!m_locks.claim(id, m_local))
    {
        trace(k_cat, k_system, "started using station {}, but player {} holds it", id, m_locks.holder(id));
        return false;
    }
    trace(k_cat, k_system, "started using station {}; claimed it{}", id, had ? " (already held)" : ", sent");
    if (!had)
    {
        ctx.out.broadcast(core::LockStateMsg{id, m_local});
    }
    return true;
}

// Two players started on the station within one round trip and the other won. The blocked interaction
// only stops the next use, so what this player already started is ended here. Only what ends without a
// result is undone on the host: cancelling its checkout or fill would fail its real customer, which the
// winner is serving.
void StationLocks::give_up(core::NetId id)
{
    UObject* obj = m_entities ? m_entities->actor(id) : nullptr;
    const Kind kind = obj ? kind_of(obj) : Kind::None;
    const bool client = m_role == core::Role::Client;
    UObject* fill = kind == Kind::Pump ? running_fill(obj) : nullptr;
    std::string done = "nothing to end";
    if (kind == Kind::Register && in_use(obj, kind))
    {
        done = !client                ? "its checkout goes on"
               : cancel_checkout(obj) ? "cancelled the checkout"
                                      : "could not cancel the checkout";
    }
    else if (fill)
    {
        done = !client ? "its fill goes on" : stop_fill(fill) ? "stopped the fill" : "could not stop the fill";
    }
    else if (kind == Kind::Wash && in_use(obj, kind))
    {
        done = put_down_pistol(station_pistol(obj)) ? "put the pistol down" : "could not put the pistol down";
    }
    else if (kind == Kind::Pump && nozzle_user(obj))
    {
        done = put_back_nozzle(obj) ? "put the nozzle back" : "could not put the nozzle back";
    }
    else if (kind == Kind::Vehicle && driven_here(obj))
    {
        done = leave_vehicle(obj) ? "got out" : "could not get out";
    }
    log_info(k_system, std::format("player {} won {} while this player was already using it; {}", m_locks.holder(id),
                                   obj ? narrow(obj->GetName()) : std::format("station {}", id), done));
}

void StationLocks::release_local(SyncContext& ctx, core::NetId id)
{
    if (m_role == core::Role::Client)
    {
        trace(k_cat, k_system, "stopped using station {}; release sent to the host", id);
        ctx.out.to_host(core::LockReleaseMsg{id});
        return;
    }
    const bool released = m_locks.release(id, m_local);
    trace(k_cat, k_system, "stopped using station {}{}", id, released ? "; released, sent" : ", which it didn't hold");
    if (released)
    {
        ctx.out.broadcast(core::LockStateMsg{id, core::k_no_player});
    }
}

std::vector<core::NetId> StationLocks::stations(EntityRegistry& entities)
{
    // Until the classes are found nothing is a station, and that must not be kept as the list.
    if (!m_register_class)
    {
        return entities.ids();
    }
    return entities.ids_where("stations", [this](UObject* obj) { return kind_of(obj) != Kind::None; });
}

void StationLocks::tick(SyncContext& ctx)
{
    EntityRegistry& entities = ctx.entities;
    const double now = ctx.now;
    m_entities = &entities;
    m_local = ctx.session.local_id();
    if (!m_running || m_local == core::k_no_player)
    {
        return;
    }
    if (!std::exchange(m_poll_now, false))
    {
        if (m_poll.waiting(now))
        {
            return;
        }
        m_poll.wait(now);
    }
    for (const core::NetId id : stations(entities))
    {
        UObject* obj = entities.actor(id);
        const Kind kind = obj ? kind_of(obj) : Kind::None;
        if (kind == Kind::None)
        {
            continue;
        }
        const bool using_now = in_use(obj, kind);
        const bool was_using = m_using.contains(id);
        if (using_now && !was_using)
        {
            m_using.insert(id);
            if (!claim_local(ctx, id))
            {
                give_up(id);
            }
        }
        else if (!using_now && was_using)
        {
            m_using.erase(id);
            m_block_logged.erase(id);
            release_local(ctx, id);
        }
    }
}

void StationLocks::on_join(SyncContext& ctx, core::PlayerId id)
{
    for (const auto& [station, holder] : m_locks.held())
    {
        ctx.out.to_player(id, core::LockStateMsg{station, holder});
    }
    trace(k_cat, k_system, "sent {} held lock(s) to player {}", m_locks.held().size(), id);
}

void StationLocks::on_left(SyncContext& ctx, core::PlayerId id)
{
    if (ctx.role != core::Role::Host)
    {
        return;
    }
    for (const core::NetId station : m_locks.release_all(id))
    {
        trace(k_cat, k_system, "player {} left; released station {}, sent", id, station);
        ctx.out.broadcast(core::LockStateMsg{station, core::k_no_player});
    }
}

void StationLocks::on_claim(SyncContext& ctx, core::PlayerId from, core::NetId station)
{
    if (!m_running)
    {
        return;
    }
    const core::PlayerId before = m_locks.holder(station);
    if (m_locks.claim(station, from))
    {
        trace(k_cat, k_system, "player {} claimed station {}; granted{}", from, station,
              before != from ? ", sent" : " (already held)");
        if (before != from)
        {
            ctx.out.broadcast(core::LockStateMsg{station, from});
        }
    }
    else
    {
        // Two players started within one round trip; the loser learns who has it.
        ctx.out.to_player(from, core::LockStateMsg{station, m_locks.holder(station)});
        log_info(k_system, std::format("player {} also started station {} that player {} holds", from, station,
                                       m_locks.holder(station)));
    }
}

void StationLocks::on_release(SyncContext& ctx, core::PlayerId from, core::NetId station)
{
    const bool released = m_running && m_locks.release(station, from);
    trace(k_cat, k_system, "player {} released station {}{}", from, station,
          released ? ", sent" : "; it didn't hold it");
    if (released)
    {
        ctx.out.broadcast(core::LockStateMsg{station, core::k_no_player});
    }
}

void StationLocks::on_state(const core::LockStateMsg& state)
{
    if (m_running)
    {
        trace(k_cat, k_system, "host: station {} is held by player {}", state.station, state.holder);
        m_locks.set(state.station, state.holder);
        if (state.holder == core::k_no_player)
        {
            m_block_logged.erase(state.station);
        }
        else if (state.holder != m_local && m_using.contains(state.station))
        {
            give_up(state.station);
        }
    }
}

} // namespace gsscoop::game
