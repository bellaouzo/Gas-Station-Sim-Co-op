#include "VehicleFuelShare.h"

#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "PlayerVehicles.h"

#include <cmath>
#include <format>
#include <string>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::FWeakObjectPtr;
using RC::Unreal::UObject;

constexpr const char* k_system = "vehicles";
constexpr float k_epsilon = core::FuelTankSync::k_epsilon;

std::string name_of(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : std::string{"a vehicle"};
}

} // namespace

void VehicleFuelShare::routes(SyncRouter& router)
{
    router.on<core::VehicleFuelDeltaMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::VehicleFuelDeltaMsg& m) { on_delta(ctx, from, m); });
    router.on<core::VehicleFuelMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::VehicleFuelMsg& m) { on_level(ctx, m); });
}

void VehicleFuelShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
}

void VehicleFuelShare::stop()
{
    m_running = false;
    m_sync.reset();
    m_actors.clear();
    m_following.clear();
    m_logged.clear();
    m_poll.reset();
    m_applied = 0;
    m_read_warned = false;
}

UObject* VehicleFuelShare::vehicle(SyncContext& ctx, core::NetId id)
{
    UObject* actor = ctx.entities.actor(id);
    return live_actor(actor) && is_player_vehicle(actor) ? actor : nullptr;
}

void VehicleFuelShare::tick(SyncContext& ctx)
{
    // Nothing a client sends reaches the host before Welcome, and the host's level sets the tank anyway.
    if (!m_running || (m_role == core::Role::Client && !ctx.session.active()) || m_poll.waiting(ctx.now))
    {
        return;
    }
    m_poll.wait(ctx.now);
    for (const core::NetId id : ctx.entities.ids_of_class(L"PlayerVehicle"))
    {
        if (UObject* actor = vehicle(ctx, id))
        {
            poll(ctx, id, actor);
        }
    }
}

void VehicleFuelShare::poll(SyncContext& ctx, core::NetId id, UObject* actor)
{
    const auto fuel = read_fuel(actor);
    if (!fuel)
    {
        if (!std::exchange(m_read_warned, true))
        {
            log_error(k_system,
                      std::format("{} has no ItemInventory fuel fields; its fuel is not shared", name_of(actor)));
        }
        return;
    }
    FWeakObjectPtr& known = m_actors[id];
    if (known.Get() != actor)
    {
        known = FWeakObjectPtr(actor);
        m_sync.rebase(id);
        m_following.erase(id);
        if (const auto last = m_sync.last_host(id); last && m_role == core::Role::Client)
        {
            m_sync.hold(*last);
        }
    }
    if (m_logged.insert(id).second)
    {
        log_info(k_system, std::format("watching the fuel of {}: {:.1f} of {:.0f} L", name_of(actor), fuel->level,
                                       fuel->capacity));
    }
    if (m_role == core::Role::Host)
    {
        if (const auto msg = m_sync.to_send(id, fuel->level, fuel->capacity))
        {
            ctx.out.broadcast(*msg);
        }
        return;
    }
    if (const auto held = m_sync.take_held(id))
    {
        apply(id, actor, *held);
        return;
    }
    // Before the host's level is in, changes here are this world loading, not the player's.
    const bool following = m_following.contains(id);
    const auto delta = following ? m_sync.report(id, fuel->level, ctx.now) : m_sync.observe(id, fuel->level);
    if (delta && following)
    {
        ctx.out.to_host(core::VehicleFuelDeltaMsg{id, *delta});
        log_verbose(k_system, std::format("sent {:+.2f} L of {}'s fuel to the host", *delta, name_of(actor)));
    }
}

void VehicleFuelShare::on_join(SyncContext& ctx, core::PlayerId player)
{
    if (!m_running)
    {
        return;
    }
    for (const core::NetId id : ctx.entities.ids_of_class(L"PlayerVehicle"))
    {
        UObject* actor = vehicle(ctx, id);
        const auto fuel = actor ? read_fuel(actor) : std::nullopt;
        if (fuel)
        {
            ctx.out.to_player(player,
                              core::VehicleFuelMsg{id, std::fmax(fuel->level, 0.f), std::fmax(fuel->capacity, 0.f)});
        }
    }
}

// The sender's game already changed its copy. A drain past empty or a pour past full is answered with the
// real level, which puts the sender back in line.
void VehicleFuelShare::on_delta(SyncContext& ctx, core::PlayerId from, const core::VehicleFuelDeltaMsg& d)
{
    if (!m_running)
    {
        return;
    }
    UObject* actor = vehicle(ctx, d.vehicle);
    const auto before = actor ? read_fuel(actor) : std::nullopt;
    if (!before)
    {
        m_sync.resend(d.vehicle);
        log_warn(k_system, std::format("player {} changed the fuel of vehicle {} by {:+.2f} L, but it can't be read "
                                       "here; it gets this machine's level once it can",
                                       from, d.vehicle, d.delta));
        return;
    }
    // Through AddFuel, like the game's own driving and jerry can, so the host's fuel events fire.
    const float adjust = core::vehicle_fuel_adjust(before->level, d.delta, before->capacity);
    if (std::fabs(adjust) >= 0.001f && !add_fuel(actor, adjust))
    {
        log_warn(k_system, std::format("could not add {:+.2f} L to {}: InventoryComponent:AddFuel failed", adjust,
                                       name_of(actor)));
    }
    const auto after = read_fuel(actor).value_or(*before);
    // The level goes out when it changed. If the tank couldn't take the whole delta it goes out anyway,
    // since the sender's copy is off by the rest.
    if (std::fabs(after.level - (before->level + d.delta)) >= k_epsilon)
    {
        m_sync.resend(d.vehicle);
    }
    if (const auto msg = m_sync.to_send(d.vehicle, after.level, after.capacity))
    {
        ctx.out.broadcast(*msg);
    }
    if (d.delta >= 0.5f)
    {
        log_info(k_system, std::format("player {} added {:.1f} L to {}; it holds {:.1f} of {:.0f} L here", from,
                                       d.delta, name_of(actor), after.level, after.capacity));
    }
    else if (before->level >= k_epsilon && after.level < k_epsilon)
    {
        log_info(k_system, std::format("player {} ran {} out of fuel; empty here too", from, name_of(actor)));
    }
    else
    {
        log_verbose(k_system, std::format("player {} changed {}'s fuel by {:+.2f} L; it holds {:.2f} L", from,
                                          name_of(actor), d.delta, after.level));
    }
}

void VehicleFuelShare::on_level(SyncContext& ctx, const core::VehicleFuelMsg& level)
{
    if (!m_running)
    {
        return;
    }
    m_sync.remember(level);
    UObject* actor = vehicle(ctx, level.vehicle);
    const auto known = m_actors.find(level.vehicle);
    if (!actor || known == m_actors.end() || known->second.Get() != actor || !read_fuel(actor))
    {
        m_sync.hold(level); // applied by the next poll, after the baseline is set
        return;
    }
    m_sync.take_held(level.vehicle); // this one is newer
    apply(level.vehicle, actor, level);
}

void VehicleFuelShare::apply(core::NetId id, UObject* actor, const core::VehicleFuelMsg& level)
{
    const auto local = read_fuel(actor);
    if (!local)
    {
        m_sync.hold(level);
        return;
    }
    const float target = m_sync.follow(id, level.level, local->level);
    // AddFuel stops at the capacity, so a bigger tank on the host has to be set first.
    if (level.capacity > 0.f && std::fabs(level.capacity - local->capacity) >= k_epsilon)
    {
        set_fuel_capacity(actor, level.capacity);
    }
    const float adjust = target - local->level;
    if (std::fabs(adjust) >= 0.001f)
    {
        add_fuel(actor, adjust);
    }
    const float actual = read_fuel(actor).value_or(*local).level;
    if (std::fabs(actual - target) >= k_epsilon)
    {
        m_sync.set_known(id, actual); // the tank couldn't take it, so there is nothing left to report
    }
    if (m_following.insert(id).second)
    {
        log_info(k_system, std::format("{} has the host's fuel: {:.1f} of {:.0f} L", name_of(actor), level.level,
                                       level.capacity));
    }
    ++m_applied;
}

std::string VehicleFuelShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("vehicle fuel: {} vehicles watched, {} host levels applied here", m_actors.size(), m_applied);
}

} // namespace gsscoop::game
