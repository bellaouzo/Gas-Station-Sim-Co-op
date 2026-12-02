#include "CustomerAnimState.h"

#include "FunctionCall.h"
#include "Log.h"
#include "RawTypes.h"
#include "ReplicaSpawn.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// Plain Blueprint bools (one byte each) on NPC_NBM_*_AnimBp_C.
struct CarFlag
{
    const wchar_t* property;
    std::uint8_t bit;
};
constexpr CarFlag k_car_flags[] = {
    {STR("Vehicle"), core::k_pose_in_vehicle},
    {STR("bCarEnterFinished"), core::k_pose_car_entered},
};

UObject* load_object(const std::string& path)
{
    const std::wstring wide = widen(path);
    if (auto* obj = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, wide.c_str()))
    {
        return obj;
    }
    UObject* kismet =
        UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__KismetSystemLibrary"));
    FunctionCall load(kismet, STR("LoadAsset_Blocking"));
    if (load.set<RawSoftPtr>("Asset", soft_ptr(wide)) && load.invoke())
    {
        return load.get<UObject*>("ReturnValue").value_or(nullptr);
    }
    return nullptr;
}

} // namespace

UObject* anim_instance(UObject* mesh)
{
    FunctionCall get(mesh, STR("GetAnimInstance"));
    return get.invoke() ? get.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

std::uint8_t read_car_flags(UObject* pawn)
{
    UObject* instance = anim_instance(field_object(pawn, STR("Mesh")));
    std::uint8_t flags = 0;
    for (const auto& f : k_car_flags)
    {
        const auto* value = instance ? instance->GetValuePtrByPropertyNameInChain<std::uint8_t>(f.property) : nullptr;
        if (value && *value)
        {
            flags |= f.bit;
        }
    }
    return flags;
}

void write_car_flags(UObject* pawn, std::uint8_t flags)
{
    UObject* instance = anim_instance(field_object(pawn, STR("Mesh")));
    for (const auto& f : k_car_flags)
    {
        if (auto* value = instance ? instance->GetValuePtrByPropertyNameInChain<std::uint8_t>(f.property) : nullptr)
        {
            *value = (flags & f.bit) ? 1 : 0;
        }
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
