// The client side of GarageShare: setting the replicas' parts to the host's, reporting this player's
// repairs, and the lifts, which are pressed on the host and follow it here.
#include "game/customers/CarControls.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"
#include "GarageParts.h"
#include "GarageShare.h"

#include <algorithm>
#include <format>
#include <map>
#include <Unreal/UObject.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "garage";
constexpr std::size_t k_max_presses = 4;

} // namespace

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
