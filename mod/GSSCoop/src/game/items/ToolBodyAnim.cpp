#include "ToolBodyAnim.h"

#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/AssetLoads.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <format>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr float k_blend_in = 0.2f;
constexpr float k_blend_out = 0.25f;
constexpr std::int32_t k_loops = 1000;

// The slot the game's own montage plays in: its first FSlotAnimationTrack, which starts with SlotName.
FName slot_of(std::string_view montage_path)
{
    UObject* montage = montage_path.empty() ? nullptr : find_or_load_object(std::string(montage_path));
    const auto* tracks = montage ? montage->GetValuePtrByPropertyNameInChain<RawArray>(STR("SlotAnimTracks")) : nullptr;
    if (tracks && tracks->data && tracks->num > 0)
    {
        return *reinterpret_cast<const FName*>(tracks->data);
    }
    return FName(STR("DefaultSlot"), FNAME_Add);
}

std::string path_of(UObject* object)
{
    return object ? narrow(object->GetPathName()) : std::string{};
}

// What the body plays on: the anim instance's skeleton, or its mesh's before the instance has one.
std::string skeleton_of(UObject* instance, UObject* mesh)
{
    UObject* skeleton = field_object(instance, STR("CurrentSkeleton"));
    return path_of(skeleton ? skeleton : field_object(field_object(mesh, STR("SkeletalMesh")), STR("Skeleton")));
}

bool playing(UObject* instance, UObject* montage)
{
    FunctionCall call(instance, STR("Montage_IsPlaying"));
    return call.set<UObject*>("Montage", montage) && call.invoke() && call.get<bool>("ReturnValue").value_or(false);
}

void stop_montage(UObject* instance, UObject* montage)
{
    if (!instance || !montage)
    {
        return;
    }
    FunctionCall call(instance, STR("Montage_Stop"));
    if (call.set<float>("InBlendOutTime", k_blend_out) && call.set<UObject*>("Montage", montage))
    {
        call.invoke();
    }
}

} // namespace

void ToolBodyAnim::set(core::PlayerId id, UObject* character, const core::ToolHold& hold, bool on, double now)
{
    if (!on || hold.body_anims.empty() || !character)
    {
        stop(id);
        return;
    }
    Playing& p = m_playing[id];
    if (p.tool != hold.body_anims.data())
    {
        stop(id);
        p = Playing{hold.body_anims.data()};
    }
    UObject* mesh = field_object(character, STR("Mesh"));
    UObject* instance = anim_instance(mesh);
    UObject* montage = p.montage.Get();
    if (!instance || now < p.next_try || (montage && p.instance.Get() == instance && playing(instance, montage)))
    {
        return;
    }
    // A puppet given another look has another skeleton, so the choice is made again.
    if (const std::string skeleton = skeleton_of(instance, mesh); !p.picking || skeleton != p.pick.skeleton())
    {
        p.pick = core::BodyAnimPick(hold.body_anims, skeleton);
        p.picking = true;
        p.failed = false;
        p.logged = false;
    }
    if (p.failed || !pick(id, character->GetWorld(), now, p))
    {
        p.next_try = p.failed ? now + k_retry : p.next_try; // only to notice a new look
        return;
    }
    p.next_try = now + k_retry;
    start(id, instance, p);
}

bool ToolBodyAnim::pick(core::PlayerId id, UWorld* world, double now, Playing& p)
{
    // Each loads in the background, in order, until one is made for this skeleton.
    while (const core::BodyAnim* next = p.pick.next())
    {
        const std::string path(next->anim);
        if (!asset_ready_waiting(world, path, now, false))
        {
            return false;
        }
        UObject* asset = find_or_load_object(path);
        p.pick.checked(asset ? path_of(field_object(asset, STR("Skeleton"))) : std::string{});
    }
    const core::BodyAnim* chosen = p.pick.chosen();
    if (!chosen)
    {
        p.failed = true;
        log_warn("items", std::format("player {}'s puppet (skeleton '{}') has no use animation made for it: {}; only "
                                      "the tool moves",
                                      id, core::short_asset_name(p.pick.skeleton()), p.pick.why_none()));
        return false;
    }
    return chosen->montage.empty() || asset_ready_waiting(world, std::string(chosen->montage), now, false);
}

void ToolBodyAnim::start(core::PlayerId id, UObject* instance, Playing& p)
{
    const core::BodyAnim& chosen = *p.pick.chosen();
    const std::string anim(chosen.anim);
    UObject* asset = find_or_load_object(anim);
    const FName slot = slot_of(chosen.montage);
    FunctionCall play(instance, STR("PlaySlotAnimationAsDynamicMontage"));
    const bool ok = asset && play.set<UObject*>("Asset", asset) && play.set<FName>("SlotNodeName", slot) &&
                    play.set<float>("BlendInTime", k_blend_in) && play.set<float>("BlendOutTime", k_blend_out) &&
                    play.set<float>("InPlayRate", 1.f) && play.set<std::int32_t>("LoopCount", k_loops) &&
                    play.set<float>("BlendOutTriggerTime", -1.f) && play.invoke();
    UObject* montage = ok ? play.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    if (!montage)
    {
        p.failed = true;
        const std::string why = !asset ? "it didn't load" : !ok ? "the call failed" : "the body refused it";
        log_warn("items", std::format("player {}'s puppet can't play '{}' in slot '{}' on skeleton '{}' ({}); only the "
                                      "tool moves",
                                      id, core::short_asset_name(anim), narrow(slot.ToString()),
                                      core::short_asset_name(p.pick.skeleton()), why));
        return;
    }
    p.instance = FWeakObjectPtr(instance);
    p.montage = FWeakObjectPtr(montage);
    if (!p.logged)
    {
        p.logged = true;
        log_info("items", std::format("player {}'s puppet plays '{}' in slot '{}' (skeleton '{}')", id,
                                      core::short_asset_name(anim), narrow(slot.ToString()),
                                      core::short_asset_name(p.pick.skeleton())));
    }
}

void ToolBodyAnim::stop(core::PlayerId id)
{
    const auto it = m_playing.find(id);
    if (it == m_playing.end())
    {
        return;
    }
    stop_montage(it->second.instance.Get(), it->second.montage.Get());
    it->second.montage = FWeakObjectPtr();
    it->second.next_try = 0.0;
}

void ToolBodyAnim::forget(core::PlayerId id)
{
    stop(id);
    m_playing.erase(id);
}

void ToolBodyAnim::clear()
{
    for (auto& [id, p] : m_playing)
    {
        stop_montage(p.instance.Get(), p.montage.Get());
    }
    m_playing.clear();
}

} // namespace gsscoop::game
