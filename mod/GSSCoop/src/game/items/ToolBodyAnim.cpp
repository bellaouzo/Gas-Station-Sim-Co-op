#include "ToolBodyAnim.h"

#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/BodyAnims.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr float k_blend_in = 0.2f;
constexpr float k_blend_out = 0.25f;
constexpr std::int32_t k_loops = 1000;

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
    if (!instance || now < p.next_try ||
        (montage && p.instance.Get() == instance && montage_playing(instance, montage)))
    {
        return;
    }
    // A puppet given another look has another skeleton, so the choice is made again.
    if (const std::string skeleton = body_skeleton(instance, mesh); !p.picking || skeleton != p.pick.skeleton())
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
    if (!pick_body_anim(world, p.pick, now))
    {
        return false;
    }
    if (!p.pick.chosen())
    {
        p.failed = true;
        log_warn("items", std::format("player {}'s puppet (skeleton '{}') has no use animation made for it: {}; only "
                                      "the tool moves",
                                      id, core::short_asset_name(p.pick.skeleton()), p.pick.why_none()));
        return false;
    }
    return true;
}

void ToolBodyAnim::start(core::PlayerId id, UObject* instance, Playing& p)
{
    const core::BodyAnim& chosen = *p.pick.chosen();
    const SlotPlay play = play_in_slot(instance, chosen, k_loops, k_blend_in, k_blend_out);
    if (!play.montage)
    {
        p.failed = true;
        log_warn("items", std::format("player {}'s puppet can't play '{}' in slot '{}' on skeleton '{}' ({}); only the "
                                      "tool moves",
                                      id, core::short_asset_name(chosen.anim), play.slot,
                                      core::short_asset_name(p.pick.skeleton()), play.why));
        return;
    }
    p.instance = FWeakObjectPtr(instance);
    p.montage = FWeakObjectPtr(play.montage);
    if (!p.logged)
    {
        p.logged = true;
        log_info("items", std::format("player {}'s puppet plays '{}' in slot '{}' (skeleton '{}')", id,
                                      core::short_asset_name(chosen.anim), play.slot,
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
    stop_montage(it->second.instance.Get(), it->second.montage.Get(), k_blend_out);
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
        stop_montage(p.instance.Get(), p.montage.Get(), k_blend_out);
    }
    m_playing.clear();
}

} // namespace gsscoop::game
