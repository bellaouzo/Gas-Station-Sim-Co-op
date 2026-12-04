#include "StationLocks.h"

#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/shop/checkout/StationUse.h"

#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <format>
#include <string>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "locks";
constexpr double k_poll_interval = 0.2;

} // namespace

void StationLocks::install(HookRegistry& hooks)
{
    // Both are Blueprint functions, so the skip lands before the register minigame or the nozzle starts.
    for (const char* path : {"/Game/Blueprints/Buildings/CashShop_BP.CashShop_BP_C:SimpleInteraction",
                             "/Game/Blueprints/Buildings/FuelStation/FuelStation_Bp.FuelStation_Bp_C:SimpleInteraction"})
    {
        hooks.block(path, k_system, [this](HookCall& call) { return blocks(call.self()); });
    }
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
    m_next_poll = 0.0;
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
        m_register_class = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/GSS2.CashShop"));
        m_pump_class = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/GSS2.FuelStation"));
    }
    if (m_register_class && obj->IsA(m_register_class))
    {
        return Kind::Register;
    }
    if (m_pump_class && obj->IsA(m_pump_class))
    {
        return Kind::Pump;
    }
    return Kind::None;
}

bool StationLocks::in_use(UObject* obj, Kind kind)
{
    if (kind == Kind::Register)
    {
        const auto* active = obj->GetValuePtrByPropertyNameInChain<bool>(STR("bMinigameActive"));
        return active && *active;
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
        return false;
    }
    if (m_block_logged.insert(id).second)
    {
        log_info(k_system, std::format("{} is in use by player {}", narrow(station->GetName()), m_locks.holder(id)));
    }
    return true;
}

bool StationLocks::claim_local(SyncContext& ctx, core::NetId id)
{
    if (m_role == core::Role::Client)
    {
        ctx.out.to_host(core::LockClaimMsg{id});
        return true;
    }
    const bool had = m_locks.holder(id) == m_local;
    if (!m_locks.claim(id, m_local))
    {
        return false;
    }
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
        done = !client                 ? "its checkout goes on"
               : cancel_checkout(obj) ? "cancelled the checkout"
                                      : "could not cancel the checkout";
    }
    else if (fill)
    {
        done = !client ? "its fill goes on" : stop_fill(fill) ? "stopped the fill" : "could not stop the fill";
    }
    else if (kind == Kind::Pump && nozzle_user(obj))
    {
        done = put_back_nozzle(obj) ? "put the nozzle back" : "could not put the nozzle back";
    }
    log_info(k_system, std::format("player {} won {} while this player was already using it; {}", m_locks.holder(id),
                                   obj ? narrow(obj->GetName()) : std::format("station {}", id), done));
}

void StationLocks::release_local(SyncContext& ctx, core::NetId id)
{
    if (m_role == core::Role::Client)
    {
        ctx.out.to_host(core::LockReleaseMsg{id});
        return;
    }
    if (m_locks.release(id, m_local))
    {
        ctx.out.broadcast(core::LockStateMsg{id, core::k_no_player});
    }
}

void StationLocks::tick(SyncContext& ctx)
{
    EntityRegistry& entities = ctx.entities;
    const double now = ctx.now;
    m_entities = &entities;
    m_local = ctx.session.local_id();
    if (!m_running || m_local == core::k_no_player || now < m_next_poll)
    {
        return;
    }
    m_next_poll = now + k_poll_interval;
    for (const core::NetId id : entities.ids())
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
}

void StationLocks::on_left(SyncContext& ctx, core::PlayerId id)
{
    if (ctx.role != core::Role::Host)
    {
        return;
    }
    for (const core::NetId station : m_locks.release_all(id))
    {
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
    if (m_running && m_locks.release(station, from))
    {
        ctx.out.broadcast(core::LockStateMsg{station, core::k_no_player});
    }
}

void StationLocks::on_state(const core::LockStateMsg& state)
{
    if (m_running)
    {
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
