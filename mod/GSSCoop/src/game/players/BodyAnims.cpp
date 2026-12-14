#include "BodyAnims.h"

#include "game/engine/AssetLoads.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const ArrayLayout k_slot_tracks{L"SlotAnimTracks", 0x18, {{L"SlotName", 0x0, 0x8}}}; // UAnimMontage

// The slot the game's own montage plays in: its first FSlotAnimationTrack.
FName slot_of(std::string_view montage_path)
{
    UObject* montage = montage_path.empty() ? nullptr : find_or_load_object(std::string(montage_path));
    const RawArray* tracks = k_slot_tracks.array(montage);
    if (tracks && tracks->data && tracks->num > 0)
    {
        return *reinterpret_cast<const FName*>(k_slot_tracks.entry(*tracks, 0));
    }
    return FName(STR("DefaultSlot"), FNAME_Add);
}

std::string path_of(UObject* object)
{
    return object ? narrow(object->GetPathName()) : std::string{};
}

} // namespace

std::string body_skeleton(UObject* instance, UObject* mesh)
{
    UObject* skeleton = field_object(instance, STR("CurrentSkeleton"));
    return path_of(skeleton ? skeleton : field_object(field_object(mesh, STR("SkeletalMesh")), STR("Skeleton")));
}

bool pick_body_anim(UWorld* world, core::BodyAnimPick& pick, double now)
{
    while (const core::BodyAnim* next = pick.next())
    {
        const std::string path(next->anim);
        if (!asset_ready_waiting(world, path, now, false))
        {
            return false;
        }
        UObject* asset = find_or_load_object(path);
        pick.checked(asset ? path_of(field_object(asset, STR("Skeleton"))) : std::string{});
    }
    const core::BodyAnim* chosen = pick.chosen();
    return !chosen || chosen->montage.empty() || asset_ready_waiting(world, std::string(chosen->montage), now, false);
}

SlotPlay play_in_slot(UObject* instance, const core::BodyAnim& anim, std::int32_t loops, float blend_in,
                      float blend_out)
{
    SlotPlay out;
    UObject* asset = find_or_load_object(std::string(anim.anim));
    const FName slot = slot_of(anim.montage);
    out.slot = narrow(slot.ToString());
    FunctionCall play(instance, STR("PlaySlotAnimationAsDynamicMontage"));
    const bool ok = asset && play.set<UObject*>("Asset", asset) && play.set<FName>("SlotNodeName", slot) &&
                    play.set<float>("BlendInTime", blend_in) && play.set<float>("BlendOutTime", blend_out) &&
                    play.set<float>("InPlayRate", 1.f) && play.set<std::int32_t>("LoopCount", loops) &&
                    play.set<float>("BlendOutTriggerTime", -1.f) && play.invoke();
    out.montage = ok ? play.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    if (!out.montage)
    {
        out.why = !asset ? "it didn't load" : !ok ? "the call failed" : "the body refused it";
    }
    return out;
}

bool montage_playing(UObject* instance, UObject* montage)
{
    if (!instance || !montage)
    {
        return false;
    }
    FunctionCall call(instance, STR("Montage_IsPlaying"));
    return call.set<UObject*>("Montage", montage) && call.invoke() && call.get<bool>("ReturnValue").value_or(false);
}

void stop_montage(UObject* instance, UObject* montage, float blend_out)
{
    if (!instance || !montage)
    {
        return;
    }
    FunctionCall call(instance, STR("Montage_Stop"));
    if (call.set<float>("InBlendOutTime", blend_out) && call.set<UObject*>("Montage", montage))
    {
        call.invoke();
    }
}

} // namespace gsscoop::game
