// The host side of GarageShare: reading the repair cars and lifts, and the parts and lift presses clients
// ask for.
#include "core/protocol/CustomerMessages.h"
#include "game/customers/CarControls.h"
#include "game/customers/CustomerActors.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "GarageParts.h"
#include "GarageShare.h"

#include <algorithm>
#include <format>
#include <map>
#include <set>
#include <Unreal/UObject.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "garage";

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

} // namespace gsscoop::game
