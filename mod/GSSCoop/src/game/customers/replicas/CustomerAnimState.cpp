#include "CustomerAnimState.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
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

UObject* load_object(const std::string& path)
{
    const std::wstring wide = widen(path);
    if (auto* obj = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, wide.c_str()))
    {
        return obj;
    }
    UObject* kismet = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr,
                                                                 STR("/Script/Engine.Default__KismetSystemLibrary"));
    FunctionCall load(kismet, STR("LoadAsset_Blocking"));
    if (load.set<RawSoftPtr>("Asset", soft_ptr(wide)) && load.invoke())
    {
        return load.get<UObject*>("ReturnValue").value_or(nullptr);
    }
    return nullptr;
}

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

} // namespace

UObject* anim_instance(UObject* mesh)
{
    FunctionCall get(mesh, STR("GetAnimInstance"));
    return get.invoke() ? get.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

std::uint8_t read_anim_flags(UObject* pawn)
{
    UObject* instance = anim_instance(field_object(pawn, STR("Mesh")));
    std::uint8_t flags = 0;
    for (const auto& f : k_anim_flags)
    {
        const auto* value = instance ? instance->GetValuePtrByPropertyNameInChain<std::uint8_t>(f.property) : nullptr;
        flags |= value && *value ? f.bit : 0;
    }
    return flags;
}

std::uint8_t read_movement_type(UObject* pawn)
{
    const auto* type = pawn->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("MovementType"));
    return type ? *type : 0;
}

UObject* AnimStateWriter::current_instance(UObject* pawn)
{
    if (m_pawn.Get() != pawn)
    {
        UObject* mesh = field_object(pawn, STR("Mesh"));
        m_pawn = FWeakObjectPtr(pawn);
        m_mesh = FWeakObjectPtr(mesh);
        m_instance_slot = mesh ? mesh->GetValuePtrByPropertyNameInChain<UObject*>(STR("AnimScriptInstance")) : nullptr;
        m_instance = FWeakObjectPtr();
        m_movement_type = pawn->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("MovementType"));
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
            m_flags[i] =
                instance ? instance->GetValuePtrByPropertyNameInChain<std::uint8_t>(k_anim_flags[i].property) : nullptr;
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

bool attached_to_car(UObject* pawn)
{
    FunctionCall get(pawn, STR("GetAttachParentActor"));
    return get.invoke() && get.get<UObject*>("ReturnValue").value_or(nullptr) != nullptr;
}

void seat_in_car(UObject* pawn, UObject* car)
{
    // The car-entry notifies read the customer's Vehicle, which a replica never got from the AI.
    if (auto** vehicle = pawn->GetValuePtrByPropertyNameInChain<UObject*>(STR("Vehicle")))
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
    if (auto* velocity = movement ? movement->GetValuePtrByPropertyNameInChain<core::Vec3>(STR("Velocity")) : nullptr)
    {
        *velocity = {};
    }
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
    UObject* mesh = UObjectGlobals::StaticFindObject<UObject*>(nullptr, pawn, mesh_name.c_str());
    UObject* instance = anim_instance(mesh);
    UObject* montage = instance ? load_object(msg.montage) : nullptr;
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
