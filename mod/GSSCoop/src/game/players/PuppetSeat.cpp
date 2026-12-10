#include "PuppetSeat.h"

#include "core/Types.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ReplicaSpawn.h"

#include <cmath>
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
constexpr float k_deg_to_rad = 0.01745329f;

bool set_visible(UObject* component, bool visible)
{
    FunctionCall call(component, STR("SetVisibility"));
    return call.set<bool>("bNewVisibility", visible) && call.set<bool>("bPropagateToChildren", true) && call.invoke();
}

bool ticking(UObject* component)
{
    FunctionCall call(component, STR("IsComponentTickEnabled"));
    return component && call.invoke() ? call.get<bool>("ReturnValue").value_or(true) : true;
}

// The capsule's place relative to the seat, so that capsule * mesh-relative lands on the seat: the inverse of
// the body mesh's relative transform. A character mesh only turns in yaw.
void capsule_offset(UObject* body, core::Vec3& loc, core::Rot3& rot)
{
    const auto* rel_loc = body->GetValuePtrByPropertyNameInChain<core::Vec3>(STR("RelativeLocation"));
    const auto* rel_rot = body->GetValuePtrByPropertyNameInChain<core::Rot3>(STR("RelativeRotation"));
    const core::Vec3 t = rel_loc ? *rel_loc : core::Vec3{};
    const float yaw = rel_rot ? rel_rot->yaw : 0.f;
    const float a = -yaw * k_deg_to_rad;
    loc = {-(t.x * std::cos(a) - t.y * std::sin(a)), -(t.x * std::sin(a) + t.y * std::cos(a)), -t.z};
    rot = {0.f, -yaw, 0.f};
}

} // namespace

bool sit_in(UObject* puppet, UObject* seat_mesh, PuppetSeat& state)
{
    UObject* body = field_object(puppet, STR("Mesh"));
    UObject* root = field_object(puppet, STR("RootComponent"));
    if (!body || !root || !seat_mesh)
    {
        return false;
    }
    FunctionCall attach(puppet, STR("K2_AttachToComponent"));
    if (!attach.set<UObject*>("Parent", seat_mesh) || !attach.set<std::uint8_t>("LocationRule", k_snap_to_target) ||
        !attach.set<std::uint8_t>("RotationRule", k_snap_to_target) ||
        !attach.set<std::uint8_t>("ScaleRule", k_keep_world) || !attach.invoke())
    {
        return false;
    }
    core::Vec3 loc;
    core::Rot3 rot;
    capsule_offset(body, loc, rot);
    FunctionCall place(root, STR("K2_SetRelativeLocationAndRotation"));
    if (place.set<core::Vec3>("NewLocation", loc) && place.set<core::Rot3>("NewRotation", rot) &&
        place.set<bool>("bTeleport", true))
    {
        place.invoke();
    }
    // Walking movement would pull an attached character to the ground; the seat carries it instead.
    UObject* movement = field_object(puppet, STR("CharacterMovement"));
    state.movement_ticked = ticking(movement);
    if (movement)
    {
        set_component_tick(movement, false);
        if (auto* velocity = movement->GetValuePtrByPropertyNameInChain<core::Vec3>(STR("Velocity")))
        {
            *velocity = {};
        }
    }
    state.hid_driver = read_bool_property(seat_mesh, STR("bVisible")).value_or(false) && set_visible(seat_mesh, false);
    state.seat = RC::Unreal::FWeakObjectPtr(seat_mesh);
    return true;
}

void stand_up(UObject* puppet, PuppetSeat& state)
{
    if (puppet)
    {
        FunctionCall detach(puppet, STR("K2_DetachFromActor"));
        if (detach.set<std::uint8_t>("LocationRule", k_keep_world) &&
            detach.set<std::uint8_t>("RotationRule", k_keep_world) &&
            detach.set<std::uint8_t>("ScaleRule", k_keep_world))
        {
            detach.invoke();
        }
        if (UObject* movement = field_object(puppet, STR("CharacterMovement")); movement && state.movement_ticked)
        {
            set_component_tick(movement, true);
        }
    }
    if (UObject* seat = state.seat.Get(); seat && state.hid_driver)
    {
        set_visible(seat, true);
    }
    state = PuppetSeat{};
}

} // namespace gsscoop::game
