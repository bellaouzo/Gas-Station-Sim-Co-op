#include "PuppetSeat.h"

#include "core/Types.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ReplicaSpawn.h"

#include <array>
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

// The digger's driver body: the master pose mesh and the parts that follow it.
constexpr std::array<const wchar_t*, 10> k_driver_parts{
    STR("SkeletalMesh"), STR("UpperBody"), STR("LowerBody"), STR("UpperArm"), STR("LowerArm"),
    STR("UpperLeg"),     STR("LowerLeg"),  STR("Hair"),      STR("Beard"),    STR("Accessories")};

bool set_visible(UObject* component, bool visible)
{
    FunctionCall call(component, STR("SetVisibility"));
    return call.set<bool>("bNewVisibility", visible) && call.set<bool>("bPropagateToChildren", false) && call.invoke();
}

void set_hidden(UObject* actor, bool hidden)
{
    FunctionCall call(actor, STR("SetActorHiddenInGame"));
    if (call.set<bool>("bNewHidden", hidden))
    {
        call.invoke();
    }
}

// FName compares without case, so "head" also finds "Head".
constexpr std::array<const wchar_t*, 3> k_head_bones{STR("head"), STR("Head_M"), STR("neck_01")};

bool ticking(UObject* component)
{
    FunctionCall call(component, STR("IsComponentTickEnabled"));
    return component && call.invoke() ? call.get<bool>("ReturnValue").value_or(true) : true;
}

} // namespace

bool sit_in(UObject* puppet, UObject* vehicle, PuppetSeat& state)
{
    UObject* seat = field_object(vehicle, STR("SkeletalMesh"));
    if (!puppet || !seat)
    {
        return false;
    }
    // The hidden puppet rides along in the seat, so it is already near the player when they get out.
    FunctionCall attach(puppet, STR("K2_AttachToComponent"));
    if (!attach.set<UObject*>("Parent", seat) || !attach.set<std::uint8_t>("LocationRule", k_snap_to_target) ||
        !attach.set<std::uint8_t>("RotationRule", k_keep_world) ||
        !attach.set<std::uint8_t>("ScaleRule", k_keep_world) || !attach.invoke())
    {
        return false;
    }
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
    set_hidden(puppet, true);
    // The game shows the driver body only on the driving machine; everyone else shows it here.
    state.shown_parts = 0;
    for (std::size_t i = 0; i < k_driver_parts.size(); ++i)
    {
        UObject* part = field_object(vehicle, k_driver_parts[i]);
        if (part && !read_bool_property(part, STR("bVisible")).value_or(true) && set_visible(part, true))
        {
            state.shown_parts |= 1u << i;
        }
    }
    state.vehicle = RC::Unreal::FWeakObjectPtr(vehicle);
    return true;
}

std::optional<core::Vec3> driver_head(const PuppetSeat& state)
{
    UObject* body = field_object(state.vehicle.Get(), STR("SkeletalMesh"));
    if (!body)
    {
        return std::nullopt;
    }
    for (const wchar_t* bone : k_head_bones)
    {
        const RC::Unreal::FName name(bone, RC::Unreal::FNAME_Add);
        FunctionCall exists(body, STR("DoesSocketExist"));
        if (!exists.set<RC::Unreal::FName>("InSocketName", name) || !exists.invoke() ||
            !exists.get<bool>("ReturnValue").value_or(false))
        {
            continue;
        }
        FunctionCall where(body, STR("GetSocketLocation"));
        if (where.set<RC::Unreal::FName>("InSocketName", name) && where.invoke())
        {
            return where.get<core::Vec3>("ReturnValue");
        }
    }
    return std::nullopt;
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
        set_hidden(puppet, false);
    }
    if (UObject* vehicle = state.vehicle.Get())
    {
        for (std::size_t i = 0; i < k_driver_parts.size(); ++i)
        {
            if (state.shown_parts & (1u << i))
            {
                if (UObject* part = field_object(vehicle, k_driver_parts[i]))
                {
                    set_visible(part, false);
                }
            }
        }
    }
    state = PuppetSeat{};
}

} // namespace gsscoop::game
