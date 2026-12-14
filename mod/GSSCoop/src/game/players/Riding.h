#pragma once
// A player riding along on a vehicle someone else drives: their own character, or their puppet on the other
// machines, attached to the vehicle at a spot beside the driver (docs/systems/vehicles.md, "Riding along").
// Game thread only.
#include "core/Types.h"

#include <optional>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

struct Riding
{
    RC::Unreal::FWeakObjectPtr actor;
    RC::Unreal::FWeakObjectPtr vehicle;
    core::Vec3 spot;            // the rider's feet, in the vehicle's frame
    bool movement_ticked{true}; // CharacterMovement ticked before, and does again on getting off
    bool puppet{};

    bool on() const { return actor.Get() != nullptr; }
};

// A point in the vehicle's frame, in the world.
core::Vec3 vehicle_point(RC::Unreal::UObject* vehicle, const core::Vec3& local);

// Attaches actor to the vehicle with its feet at spot and stops its movement. A puppet turns with the vehicle;
// the local character keeps turning with the camera. False if the attach fails.
bool get_on(RC::Unreal::UObject* actor, RC::Unreal::UObject* vehicle, const core::Vec3& spot, bool puppet,
            Riding& state);
// Undoes get_on and puts the actor at step_off (world) when given. The character falls to the ground from there.
void get_off(Riding& state, std::optional<core::Vec3> step_off);

} // namespace gsscoop::game
