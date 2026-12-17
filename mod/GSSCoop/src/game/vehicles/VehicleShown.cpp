// VehicleShare, the vehicles another player drives: held still here and put where that player's poses say.
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "PlayerVehicles.h"
#include "VehicleShare.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::FWeakObjectPtr;
using RC::Unreal::UObject;

constexpr const char* k_system = "vehicles";

core::Pose pose_of(const core::VehiclePoseMsg& msg)
{
    return core::Pose{msg.pos, msg.rot, {}};
}

core::Pose arm_of(const core::VehiclePoseMsg& msg)
{
    return core::Pose{core::Vec3{msg.hold, msg.target_hold, 0.f}, {}, {}};
}

} // namespace

void VehicleShare::show(core::NetId id, core::PlayerId from, const core::VehiclePoseMsg& msg, double now)
{
    UObject* vehicle = m_entities->actor(id);
    if (live_actor(vehicle) && driven_here(vehicle))
    {
        return; // the seat lock sorts out who keeps it
    }
    m_mine[id].cancel();
    Shown& shown = m_shown[id];
    if (shown.driver != from)
    {
        // A new driver has its own clock and sequence numbers.
        shown.driver = from;
        shown.motion = core::Interpolator{};
        shown.arm = core::Interpolator{};
        shown.last = core::VehiclePoseMsg{};
        log_info(k_system, std::format("player {} is driving {}", from, name_of(vehicle)));
    }
    shown.motion.push(core::PlayerTransform{from, msg.seq, msg.time, pose_of(msg)}, now);
    shown.arm.push(core::PlayerTransform{from, msg.seq, msg.time, arm_of(msg)}, now);
    const bool pour = (msg.flags & core::k_drive_pouring) != 0 && (shown.last.flags & core::k_drive_pouring) == 0;
    shown.last = msg;
    if (live_actor(vehicle))
    {
        hold(vehicle, id);
        write_vehicle(vehicle, msg);
        m_effects.heard(id, vehicle, msg, now);
        if (pour)
        {
            log_info(k_system, std::format("player {} empties the bucket of {}{}", from, name_of(vehicle),
                                           play_pour(vehicle) ? "" : "; could not play the pour here"));
        }
    }
}

void VehicleShare::stop_showing(core::NetId id, const core::VehiclePoseMsg* last)
{
    const auto it = m_shown.find(id);
    const core::VehiclePoseMsg* final_pose = last ? last : it != m_shown.end() ? &it->second.last : nullptr;
    UObject* vehicle = m_entities ? m_entities->actor(id) : nullptr;
    if (final_pose && live_actor(vehicle) && !driven_here(vehicle))
    {
        hold(vehicle, id);
        place_actor(vehicle, pose_of(*final_pose));
        write_arm(vehicle, final_pose->hold, final_pose->target_hold);
        write_vehicle(vehicle, *final_pose);
        log_info(k_system, std::format("{} stopped at the other player's spot", name_of(vehicle)));
    }
    m_effects.ended(id);
    if (it != m_shown.end())
    {
        m_shown.erase(it);
    }
}

void VehicleShare::place_shown(double now)
{
    for (auto it = m_shown.begin(); it != m_shown.end();)
    {
        UObject* vehicle = m_entities->actor(it->first);
        if (!live_actor(vehicle))
        {
            ++it;
            continue;
        }
        if (driven_here(vehicle))
        {
            it = m_shown.erase(it);
            continue;
        }
        hold(vehicle, it->first);
        if (const auto pose = it->second.motion.sample(now))
        {
            place_actor(vehicle, *pose);
        }
        if (const auto arm = it->second.arm.sample(now))
        {
            write_arm(vehicle, arm->pos.x, arm->pos.y);
        }
        if ((it->second.last.flags & core::k_drive_pouring) != 0)
        {
            follow_pour_sand(vehicle);
        }
        ++it;
    }
}

void VehicleShare::hold(UObject* vehicle, core::NetId id)
{
    const auto it = m_held.find(id);
    if (it != m_held.end() && it->second.Get() == vehicle)
    {
        return;
    }
    hold_still(vehicle);
    m_held[id] = FWeakObjectPtr(vehicle);
    log_info(k_system, std::format("{} follows the other player's game now (physics off here)", name_of(vehicle)));
}

void VehicleShare::release(core::NetId id)
{
    const auto it = m_held.find(id);
    if (it == m_held.end())
    {
        return;
    }
    if (UObject* vehicle = it->second.Get(); live_actor(vehicle))
    {
        let_drive(vehicle);
        log_info(k_system, std::format("{} is driven here; physics back on", name_of(vehicle)));
    }
    m_held.erase(it);
}

} // namespace gsscoop::game
