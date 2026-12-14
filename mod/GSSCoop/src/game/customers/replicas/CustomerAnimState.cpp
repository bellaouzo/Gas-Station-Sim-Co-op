#include "CustomerAnimState.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

#include <iterator>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::uint8_t k_keep_world = 1; // EAttachmentRule::KeepWorld / EDetachmentRule::KeepWorld

// Plain Blueprint bools (one byte each) on NPC_NBM_*_AnimBp_C.
struct AnimFlag
{
    const wchar_t* property;
    std::uint8_t bit;
};
constexpr AnimFlag k_anim_flags[] = {
    {STR("Vehicle"), core::k_pose_anim_vehicle},
    {STR("Ground"), core::k_pose_anim_ground},
    {STR("bCarEnterFinished"), core::k_pose_anim_entered},
};

// The host reads these for every customer on every pose send, so each is found once per class.
const Prop<std::uint8_t> k_anim_flag_props[] = {
    Prop<std::uint8_t>{k_anim_flags[0].property, Miss::Quiet},
    Prop<std::uint8_t>{k_anim_flags[1].property, Miss::Quiet},
    Prop<std::uint8_t>{k_anim_flags[2].property, Miss::Quiet},
};
const Prop<UObject*> k_mesh{STR("Mesh"), Miss::Quiet};
const Prop<UObject*> k_anim_script_instance{STR("AnimScriptInstance"), Miss::Quiet};
const Prop<std::uint8_t> k_movement_type{STR("MovementType"), Miss::Quiet};
const Prop<UObject*> k_root_component{STR("RootComponent"), Miss::Quiet};
const Prop<UObject*> k_attach_parent{STR("AttachParent"), Miss::Quiet};
const Prop<UObject*> k_vehicle{STR("Vehicle"), Miss::Quiet};
const Prop<core::Vec3> k_velocity{STR("Velocity")};
// What a client writes on its replicas. The anim Blueprints load with the first customer, so a session
// that starts before that checks them on the first write.
const LayoutTable k_layout{
    "customer animation",
    {{L"/Script/GSS2.AICharacterBase", {&k_movement_type, &k_vehicle}},
     {L"/Script/Engine.SkeletalMeshComponent", {&k_anim_script_instance}},
     {L"/Script/Engine.MovementComponent", {&k_velocity}},
     {L"/Game/Assets/Characters/NewBaseMesh/NPC_NBM_Male_AnimBp.NPC_NBM_Male_AnimBp_C",
      {&k_anim_flag_props[0], &k_anim_flag_props[1], &k_anim_flag_props[2]}},
     {L"/Game/Assets/Characters/NewBaseMesh/Female/NPC_NBM_Female_AnimBp.NPC_NBM_Female_AnimBp_C",
      {&k_anim_flag_props[0], &k_anim_flag_props[1], &k_anim_flag_props[2]}}}};

// What GetAnimInstance returns, read from the mesh when the property is there.
UObject* body_anim_instance(UObject* pawn)
{
    UObject* mesh = k_mesh.object(pawn);
    if (!mesh)
    {
        return nullptr;
    }
    return k_anim_script_instance.ptr(mesh) ? k_anim_script_instance.object(mesh) : anim_instance(mesh);
}

} // namespace

bool check_anim_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

UObject* anim_instance(UObject* mesh)
{
    FunctionCall get(mesh, STR("GetAnimInstance"));
    return get.invoke() ? get.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

std::uint8_t read_anim_flags(UObject* pawn)
{
    UObject* instance = body_anim_instance(pawn);
    std::uint8_t flags = 0;
    for (std::size_t i = 0; i < std::size(k_anim_flags); ++i)
    {
        const std::uint8_t* value = k_anim_flag_props[i].ptr(instance);
        flags |= value && *value ? k_anim_flags[i].bit : 0;
    }
    return flags;
}

std::uint8_t read_movement_type(UObject* pawn)
{
    return k_movement_type.get(pawn).value_or(0);
}

UObject* AnimStateWriter::current_instance(UObject* pawn)
{
    if (m_pawn.Get() != pawn)
    {
        UObject* mesh = field_object(pawn, STR("Mesh"));
        m_pawn = FWeakObjectPtr(pawn);
        m_mesh = FWeakObjectPtr(mesh);
        m_instance_slot = k_anim_script_instance.ptr(mesh);
        m_instance = FWeakObjectPtr();
        m_movement_type = k_movement_type.ptr(pawn);
    }
    UObject* mesh = m_mesh.Get();
    if (!mesh)
    {
        return nullptr;
    }
    // The slot is what GetAnimInstance returns; fall back to the call if the property isn't there.
    UObject* instance = m_instance_slot ? *m_instance_slot : anim_instance(mesh);
    if (instance != m_instance.Get())
    {
        m_instance = FWeakObjectPtr(instance);
        for (std::size_t i = 0; i < std::size(k_anim_flags); ++i)
        {
            m_flags[i] = k_anim_flag_props[i].ptr(instance);
        }
    }
    return instance;
}

void AnimStateWriter::write(UObject* pawn, std::uint8_t flags, std::uint8_t movement_type)
{
    if (current_instance(pawn))
    {
        for (std::size_t i = 0; i < std::size(k_anim_flags); ++i)
        {
            const std::uint8_t value = (flags & k_anim_flags[i].bit) ? 1 : 0;
            if (m_flags[i] && *m_flags[i] != value)
            {
                *m_flags[i] = value;
            }
        }
    }
    if (m_movement_type && *m_movement_type != movement_type)
    {
        *m_movement_type = movement_type;
    }
}

bool set_velocity(UObject* movement, const core::Vec3& velocity)
{
    return k_velocity.set(movement, velocity);
}

bool attached_to_car(UObject* pawn)
{
    // GetAttachParentActor is the owner of the root component's attach parent; the two properties say
    // the same without a call.
    if (UObject** root = k_root_component.ptr(pawn))
    {
        if (!*root)
        {
            return false;
        }
        if (UObject** parent = k_attach_parent.ptr(*root))
        {
            return *parent != nullptr;
        }
    }
    FunctionCall get(pawn, STR("GetAttachParentActor"));
    return get.invoke() && get.get<UObject*>("ReturnValue").value_or(nullptr) != nullptr;
}

void seat_in_car(UObject* pawn, UObject* car)
{
    // The car-entry notifies read the customer's Vehicle, which a replica never got from the AI.
    if (UObject** vehicle = k_vehicle.ptr(pawn))
    {
        *vehicle = car;
    }
    FunctionCall attach(pawn, STR("K2_AttachToActor"));
    if (attach.set<UObject*>("ParentActor", car) && attach.set<std::uint8_t>("LocationRule", k_keep_world) &&
        attach.set<std::uint8_t>("RotationRule", k_keep_world) && attach.set<std::uint8_t>("ScaleRule", k_keep_world))
    {
        attach.invoke();
    }
    // The replica's movement tick is off, so the last walking speed would keep its legs moving.
    UObject* movement = field_object(pawn, STR("CharacterMovement"));
    set_velocity(movement, {});
}

void leave_car(UObject* pawn)
{
    FunctionCall detach(pawn, STR("K2_DetachFromActor"));
    if (detach.set<std::uint8_t>("LocationRule", k_keep_world) &&
        detach.set<std::uint8_t>("RotationRule", k_keep_world) && detach.set<std::uint8_t>("ScaleRule", k_keep_world))
    {
        detach.invoke();
    }
}

core::CustomerMontageMsg describe_montage(core::NetId id, UObject* mesh, UObject* montage, float rate, float start)
{
    return core::CustomerMontageMsg{id, narrow(mesh->GetName()), narrow(montage->GetPathName()), rate, start};
}

bool play_montage(UObject* pawn, const core::CustomerMontageMsg& msg)
{
    const std::wstring mesh_name = widen(msg.mesh);
    UObject* mesh = find_child(pawn, mesh_name);
    UObject* instance = anim_instance(mesh);
    UObject* montage = instance ? find_or_load_object(msg.montage) : nullptr;
    if (!montage)
    {
        return false;
    }
    FunctionCall play(instance, STR("Montage_Play"));
    const bool ok = play.set<UObject*>("MontageToPlay", montage) && play.set<float>("InPlayRate", msg.rate) &&
                    play.set<float>("InTimeToStartMontageAt", msg.start) && play.set<bool>("bStopAllMontages", true);
    return ok && play.invoke();
}

} // namespace gsscoop::game
