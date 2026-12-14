#include "Riding.h"

#include "core/sync/ToolHold.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/PuppetCollision.h"

#include <cstdint>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

// EAttachmentRule / EDetachmentRule
constexpr std::uint8_t k_keep_world = 1;
constexpr std::uint8_t k_snap_to_target = 2;
// EMovementMode
constexpr std::uint8_t k_move_falling = 3;

bool ticking(UObject* component)
{
    FunctionCall call(component, STR("IsComponentTickEnabled"));
    return component && call.invoke() ? call.get<bool>("ReturnValue").value_or(true) : true;
}

bool attach(UObject* actor, UObject* parent, bool turn_with_it)
{
    FunctionCall call(actor, STR("K2_AttachToComponent"));
    return call.set<UObject*>("Parent", parent) && call.set<std::uint8_t>("LocationRule", k_snap_to_target) &&
           call.set<std::uint8_t>("RotationRule", turn_with_it ? k_snap_to_target : k_keep_world) &&
           call.set<std::uint8_t>("ScaleRule", k_keep_world) && call.invoke();
}

void detach(UObject* actor)
{
    FunctionCall call(actor, STR("K2_DetachFromActor"));
    if (call.set<std::uint8_t>("LocationRule", k_keep_world) && call.set<std::uint8_t>("RotationRule", k_keep_world) &&
        call.set<std::uint8_t>("ScaleRule", k_keep_world))
    {
        call.invoke();
    }
}

bool move_relative(UObject* actor, const core::Vec3& at)
{
    FunctionCall call(actor, STR("K2_SetActorRelativeLocation"));
    return call.set<core::Vec3>("NewRelativeLocation", at) && call.set<bool>("bTeleport", true) && call.invoke();
}

void move_to(UObject* actor, const core::Vec3& at)
{
    FunctionCall call(actor, STR("K2_SetActorLocation"));
    if (call.set<core::Vec3>("NewLocation", at) && call.set<bool>("bTeleport", true))
    {
        call.invoke();
    }
}

void set_movement_mode(UObject* movement, std::uint8_t mode)
{
    FunctionCall call(movement, STR("SetMovementMode"));
    if (call.set<std::uint8_t>("NewMovementMode", mode))
    {
        call.invoke();
    }
}

float half_height(UObject* actor)
{
    const auto capsule = pawn_capsule(actor);
    return capsule ? capsule->half_height : 0.f;
}

} // namespace

core::Vec3 vehicle_point(UObject* vehicle, const core::Vec3& local)
{
    core::Vec3 pos;
    core::Rot3 rot;
    read_pose(vehicle, pos, rot);
    const core::Vec3 off = core::rotate(rot, local);
    return {pos.x + off.x, pos.y + off.y, pos.z + off.z};
}

bool get_on(UObject* actor, UObject* vehicle, const core::Vec3& spot, bool puppet, Riding& state)
{
    UObject* root = field_object(vehicle, STR("RootComponent"));
    if (!actor || !root || !attach(actor, root, puppet))
    {
        return false;
    }
    // The capsule's centre is half its height above the feet.
    move_relative(actor, core::Vec3{spot.x, spot.y, spot.z + half_height(actor)});
    UObject* movement = field_object(actor, STR("CharacterMovement"));
    state.movement_ticked = ticking(movement);
    if (movement)
    {
        if (!puppet)
        {
            FunctionCall(movement, STR("DisableMovement")).invoke();
        }
        set_component_tick(movement, false);
        // The animation reads the speed, which would keep the legs walking.
        set_velocity(movement, {});
    }
    state.actor = RC::Unreal::FWeakObjectPtr(actor);
    state.vehicle = RC::Unreal::FWeakObjectPtr(vehicle);
    state.spot = spot;
    state.puppet = puppet;
    return true;
}

void get_off(Riding& state, std::optional<core::Vec3> step_off)
{
    UObject* actor = state.actor.Get();
    if (actor && !actor->IsUnreachable())
    {
        detach(actor);
        if (step_off)
        {
            move_to(actor, core::Vec3{step_off->x, step_off->y, step_off->z + half_height(actor)});
        }
        UObject* movement = field_object(actor, STR("CharacterMovement"));
        if (movement && state.movement_ticked)
        {
            set_component_tick(movement, true);
        }
        if (movement && !state.puppet)
        {
            set_movement_mode(movement, k_move_falling);
        }
    }
    state = Riding{};
}

} // namespace gsscoop::game
