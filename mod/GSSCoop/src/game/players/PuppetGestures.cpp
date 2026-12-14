#include "PuppetGestures.h"

#include "BodyAnims.h"
#include "core/sync/Gestures.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "PuppetManager.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "players";
constexpr float k_blend_in = 0.15f;
constexpr float k_blend_out = 0.25f;
constexpr std::int32_t k_loops = 1000;

} // namespace

void PuppetGestures::play(core::PlayerId id, core::Gesture gesture, double now)
{
    Body& body = m_bodies[id];
    body.pending = gesture;
    body.pending_until = now + k_late;
    log_verbose(k_system, std::format("player {} {}", id, core::gesture_name(gesture)));
}

void PuppetGestures::hold(core::PlayerId id, std::optional<core::Gesture> loop)
{
    const auto it = m_bodies.find(id);
    if (!loop && (it == m_bodies.end() || !it->second.loop))
    {
        return;
    }
    Body& body = it != m_bodies.end() ? it->second : m_bodies[id];
    if (body.loop != loop)
    {
        body.loop = loop;
        body.next_loop_try = 0.0;
    }
}

void PuppetGestures::update(UWorld* world, double now)
{
    for (auto& [id, body] : m_bodies)
    {
        update_body(world, id, body, now);
    }
}

void PuppetGestures::update_body(UWorld* world, core::PlayerId id, Body& body, double now)
{
    if (!body.pending && !body.loop && !body.playing)
    {
        return;
    }
    UObject* character = m_puppets.character(id);
    UObject* mesh = field_object(character, STR("Mesh"));
    UObject* instance = anim_instance(mesh);
    if (!instance)
    {
        body.pending.reset();
        return;
    }
    if (body.instance.Get() != instance)
    {
        body.playing.reset(); // a new look: what played was on the old body
        body.montage = FWeakObjectPtr();
    }
    const bool busy = montage_playing(instance, body.montage.Get());
    bool waiting = false;
    if (body.pending && now > body.pending_until)
    {
        log_verbose(k_system, std::format("player {}'s puppet skips '{}': its animation took too long to load", id,
                                          core::gesture_name(*body.pending)));
        body.pending.reset();
    }
    if (body.pending)
    {
        const core::Gesture gesture = *body.pending;
        const std::string skeleton = body_skeleton(instance, mesh);
        if (const core::BodyAnim* anim = choose(world, id, gesture, skeleton, now, waiting))
        {
            start(id, body, instance, gesture, *anim, skeleton);
        }
        if (!waiting)
        {
            body.pending.reset();
        }
        return;
    }
    if (!body.loop)
    {
        if (busy && body.playing && core::gesture_loops(*body.playing))
        {
            stop(body);
        }
        if (!busy)
        {
            body.playing.reset();
        }
        return;
    }
    // A one-off plays out first and the loop keeps going; one the body dropped starts again.
    const bool keep = busy && body.playing && (body.playing == body.loop || !core::gesture_loops(*body.playing));
    if (keep || now < body.next_loop_try)
    {
        return;
    }
    const std::string skeleton = body_skeleton(instance, mesh);
    if (const core::BodyAnim* anim = choose(world, id, *body.loop, skeleton, now, waiting))
    {
        start(id, body, instance, *body.loop, *anim, skeleton);
    }
    if (!waiting)
    {
        body.next_loop_try = now + k_loop_retry;
    }
}

const core::BodyAnim* PuppetGestures::choose(UWorld* world, core::PlayerId id, core::Gesture gesture,
                                             const std::string& skeleton, double now, bool& waiting)
{
    if (skeleton.empty())
    {
        waiting = true;
        return nullptr;
    }
    auto [it, added] = m_choices.try_emplace({skeleton, gesture});
    Choice& choice = it->second;
    if (added)
    {
        choice.pick = core::BodyAnimPick(core::gesture_anims(gesture), skeleton);
    }
    if (!pick_body_anim(world, choice.pick, now))
    {
        waiting = true;
        return nullptr;
    }
    if (!choice.pick.chosen() && !choice.told)
    {
        choice.told = true;
        log_warn(k_system,
                 std::format("player {}'s puppet (skeleton '{}') has no animation for '{}': {}", id,
                             core::short_asset_name(skeleton), core::gesture_name(gesture), choice.pick.why_none()));
    }
    return choice.pick.chosen();
}

void PuppetGestures::start(core::PlayerId id, Body& body, UObject* instance, core::Gesture gesture,
                           const core::BodyAnim& anim, const std::string& skeleton)
{
    const bool loops = core::gesture_loops(gesture);
    const SlotPlay play = play_in_slot(instance, anim, loops ? k_loops : 1, k_blend_in, k_blend_out);
    const std::string what = std::format("'{}' in slot '{}' (skeleton '{}')", core::short_asset_name(anim.anim),
                                         play.slot, core::short_asset_name(skeleton));
    bool& once = m_started_once[{skeleton, gesture}];
    if (!play.montage)
    {
        if (!once)
        {
            once = true;
            log_warn(k_system, std::format("player {}'s puppet can't play {} for '{}': {}", id, what,
                                           core::gesture_name(gesture), play.why));
        }
        return;
    }
    body.instance = FWeakObjectPtr(instance);
    body.montage = FWeakObjectPtr(play.montage);
    body.playing = gesture;
    const std::string line = std::format("player {}'s puppet {}: plays {}", id, core::gesture_name(gesture), what);
    if (!once)
    {
        once = true;
        log_info(k_system, line);
    }
    else
    {
        log_verbose(k_system, line);
    }
}

void PuppetGestures::stop(Body& body)
{
    stop_montage(body.instance.Get(), body.montage.Get(), k_blend_out);
    body.montage = FWeakObjectPtr();
    body.playing.reset();
}

void PuppetGestures::forget(core::PlayerId id)
{
    if (const auto it = m_bodies.find(id); it != m_bodies.end())
    {
        stop(it->second);
        m_bodies.erase(it);
    }
}

void PuppetGestures::clear()
{
    for (auto& [id, body] : m_bodies)
    {
        stop(body);
    }
    m_bodies.clear();
}

} // namespace gsscoop::game
