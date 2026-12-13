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
    if (!on || hold.body_anim.empty() || !character)
    {
        stop(id);
        return;
    }
    Playing& p = m_playing[id];
    if (p.anim != hold.body_anim)
    {
        stop(id);
        p = Playing{std::string(hold.body_anim)};
    }
    UObject* instance = anim_instance(field_object(character, STR("Mesh")));
    UObject* montage = p.montage.Get();
    if (p.failed || !instance || now < p.next_try ||
        (montage && p.instance.Get() == instance && playing(instance, montage)))
    {
        return;
    }
    // Both load in the background the first time; the loop starts once they are in.
    UWorld* world = character->GetWorld();
    const bool anim_in = asset_ready_waiting(world, p.anim, now, false);
    if (!anim_in ||
        !(hold.body_montage.empty() || asset_ready_waiting(world, std::string(hold.body_montage), now, false)))
    {
        return;
    }
    p.next_try = now + k_retry;
    start(id, instance, hold, p);
}

void ToolBodyAnim::start(core::PlayerId id, UObject* instance, const core::ToolHold& hold, Playing& p)
{
    UObject* asset = find_or_load_object(p.anim);
    const FName slot = slot_of(hold.body_montage);
    FunctionCall play(instance, STR("PlaySlotAnimationAsDynamicMontage"));
    const bool ok = asset && play.set<UObject*>("Asset", asset) && play.set<FName>("SlotNodeName", slot) &&
                    play.set<float>("BlendInTime", k_blend_in) && play.set<float>("BlendOutTime", k_blend_out) &&
                    play.set<float>("InPlayRate", 1.f) && play.set<std::int32_t>("LoopCount", k_loops) &&
                    play.set<float>("BlendOutTriggerTime", -1.f) && play.invoke();
    UObject* montage = ok ? play.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    if (!montage)
    {
        p.failed = true;
        log_warn("items",
                 std::format("player {}'s puppet can't play '{}'; only the tool moves", id, short_class_name(p.anim)));
        return;
    }
    p.instance = FWeakObjectPtr(instance);
    p.montage = FWeakObjectPtr(montage);
    if (!p.logged)
    {
        p.logged = true;
        log_info("items", std::format("player {}'s puppet plays '{}' in slot '{}'", id, short_class_name(p.anim),
                                      narrow(slot.ToString())));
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
