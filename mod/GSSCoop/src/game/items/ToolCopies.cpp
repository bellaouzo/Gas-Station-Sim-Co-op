// The copies ToolCarry shows of other players' tools: loading their meshes and animations, spawning the
// parts, and keeping them in the holder's hand.
#include "common/Platform.h"
#include "game/engine/ActorRead.h"
#include "game/engine/AssetLoads.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/PuppetManager.h"
#include "ToolCarry.h"
#include "ToolMeshes.h"

#include <algorithm>
#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "items";

// Where the hand would be on a puppet without one: by its right hip.
constexpr core::Vec3 k_side{15.f, 25.f, 0.f};

// Showing a copy that took longer than this is logged.
constexpr double k_slow_show = 0.005;

// The tool's class and its parents, without paths, to look its hold up by.
std::vector<std::string> class_names(const std::string& path)
{
    std::vector<std::string> names{short_class_name(path)};
    UObject* cls = find_or_load_object(path);
    for (UClass* c = cls && cls->IsA<UClass>() ? static_cast<UClass*>(cls) : nullptr; c; c = c->GetSuperClass())
    {
        names.push_back(narrow(c->GetName()));
    }
    return names;
}

core::Box add_box(const core::Box& a, const core::Box& b)
{
    if (a.empty())
    {
        return b;
    }
    if (b.empty())
    {
        return a;
    }
    return {{std::min(a.min.x, b.min.x), std::min(a.min.y, b.min.y), std::min(a.min.z, b.min.z)},
            {std::max(a.max.x, b.max.x), std::max(a.max.y, b.max.y), std::max(a.max.z, b.max.z)}};
}

bool anims_ready(UWorld* world, const core::ToolCarryMsg& state, double now)
{
    bool ready = true;
    for (const auto& part : state.parts)
    {
        ready = (part.anim.empty() || asset_ready_waiting(world, part.anim, now, false)) && ready;
    }
    return ready;
}

// Asking starts every load at once; the copy spawns when they are all in. None of them is ever finished on
// the game thread: a copy that shows late is better than a frozen frame.
bool assets_ready(UWorld* world, const core::ToolCarryMsg& state, double now)
{
    bool ready = asset_ready_waiting(world, state.tool_class, now, false);
    for (const auto& part : state.parts)
    {
        ready = asset_ready_waiting(world, part.mesh, now, false) && ready;
    }
    return anims_ready(world, state, now) && ready;
}

} // namespace

void ToolCarry::show(UWorld* world, core::PlayerId id, Copy& copy, double now)
{
    UObject* puppet = m_puppets.actor(id);
    if (!puppet)
    {
        clear_parts(copy); // shown again once the puppet is back
        m_body.stop(id);
        return;
    }
    if (!copy.spawned && !copy.failed && assets_ready(world, copy.state, now))
    {
        spawn_copy(world, id, copy);
    }
    if (copy.spawned && !copy.animated && anims_ready(world, copy.state, now))
    {
        const double started = platform::now_seconds();
        animate(id, copy);
        if (const double took = platform::now_seconds() - started; took >= k_slow_show)
        {
            log_info("perf", std::format("giving player {}'s {} its new animation took {:.0f} ms", id,
                                         short_class_name(copy.state.tool_class), took * 1000.0));
        }
    }
    const bool new_puppet = copy.puppet.Get() != puppet;
    for (std::size_t i = 0; i < copy.parts.size() && i < copy.state.parts.size(); ++i)
    {
        UObject* actor = copy.parts[i].actor.Get();
        if (actor && new_puppet)
        {
            attach_part(actor, puppet);
        }
        if (actor && !copy.scaled)
        {
            set_part_scale(actor, copy.state.parts[i].scale);
        }
    }
    copy.puppet = FWeakObjectPtr(puppet);
    copy.scaled = true;
    if (!copy.parts.empty())
    {
        place(id, puppet, copy, now);
    }
}

void ToolCarry::spawn_copy(UWorld* world, core::PlayerId id, Copy& copy)
{
    const double started = platform::now_seconds();
    const std::string tool = short_class_name(copy.state.tool_class);
    copy.bounds = {};
    std::size_t spawned = 0;
    std::size_t animated = 0;
    for (const auto& part : copy.state.parts)
    {
        bool fresh = false;
        ToolCopyPart taken = m_pool.take(world, part, fresh);
        UObject* actor = taken.actor.Get();
        if (!actor)
        {
            copy.failed = true;
            log_warn(k_system, std::format("could not show player {}'s {}: mesh '{}' not found", id, tool, part.mesh));
        }
        else
        {
            copy.bounds = add_box(copy.bounds, part_bounds(actor, part));
            spawned += fresh ? 1 : 0;
            animated += taken.anim != part.anim ? 1 : 0;
        }
        copy.parts.push_back(std::move(taken));
    }
    copy.hold = core::hold_for(class_names(copy.state.tool_class));
    float lean = 0.f;
    copy.down = core::down_end(copy.hold, copy.state.grip, copy.bounds, &lean);
    if (copy.hold.far_end_down && !copy.bounds.empty())
    {
        constexpr const char* k_axes = "xyz";
        log_info(k_system,
                 std::format("player {}'s {} stands on its {}{} end ({}, lean {:.2f})", id, tool,
                             copy.down < 0 ? '-' : '+', k_axes[core::long_axis(copy.bounds)],
                             lean >= 0.2f ? "the end its holder sees ahead and below" : "no clear end, the low one",
                             lean));
    }
    copy.spawned = true;
    copy.animated = false;
    copy.scaled = false;
    copy.puppet = FWeakObjectPtr();
    animate(id, copy);
    if (const double took = platform::now_seconds() - started; took >= k_slow_show)
    {
        log_info("perf", std::format("showing player {}'s {} took {:.0f} ms ({} of {} copies new, {} given an "
                                     "animation)",
                                     id, tool, took * 1000.0, spawned, copy.parts.size(), animated));
    }
}

// Only the parts whose animation changed are given the new one; a kept copy may already play it.
void ToolCarry::animate(core::PlayerId id, Copy& copy)
{
    const std::string tool = short_class_name(copy.state.tool_class);
    for (std::size_t i = 0; i < copy.parts.size() && i < copy.state.parts.size(); ++i)
    {
        const core::ToolPart& part = copy.state.parts[i];
        ToolCopyPart& taken = copy.parts[i];
        UObject* actor = taken.actor.Get();
        if (!actor || taken.anim == part.anim)
        {
            continue;
        }
        taken.anim = part.anim;
        if (!animate_part(actor, part))
        {
            log_warn(k_system, std::format("player {}'s {} can't play '{}'; it shows unanimated", id, tool,
                                           short_class_name(part.anim)));
        }
        else if (!part.anim.empty())
        {
            log_info(k_system, std::format("player {}'s {} plays '{}'", id, tool, short_class_name(part.anim)));
        }
    }
    copy.animated = true;
}

// Every frame: the hand moves with the puppet's animation.
void ToolCarry::place(core::PlayerId id, UObject* puppet, Copy& copy, double now)
{
    core::Pose body;
    read_pose(puppet, body.pos, body.rot);
    const core::Vec3 side = core::rotate({0.f, body.rot.yaw, 0.f}, k_side);
    const core::Vec3 hand = m_hands.right_hand(id, puppet)
                                .value_or(core::Vec3{body.pos.x + side.x, body.pos.y + side.y, body.pos.z + side.z});
    core::Pose root = core::tool_root(copy.hold, copy.state.grip, copy.bounds, hand, body.rot.yaw, copy.down);
    const auto phase = copy.use.at(now);
    if (phase && copy.hold.use != core::UseMotion::None)
    {
        root = core::swing_about(root, core::hold_point(copy.hold, hand, body.rot.yaw), body.rot.yaw,
                                 core::use_motion(copy.hold.use, phase->t, phase->weight));
        if (!copy.use_logged)
        {
            copy.use_logged = true;
            log_info(k_system, std::format("player {} uses the tool {}", id, short_class_name(copy.state.tool_class)));
        }
    }
    m_body.set(id, m_puppets.character(id), copy.hold, phase.has_value(), now);
    for (std::size_t i = 0; i < copy.parts.size() && i < copy.state.parts.size(); ++i)
    {
        if (UObject* actor = copy.parts[i].actor.Get())
        {
            set_world_pose(actor, core::part_pose(root, copy.state.parts[i]));
        }
    }
}

void ToolCarry::clear_parts(Copy& copy)
{
    for (std::size_t i = 0; i < copy.parts.size(); ++i)
    {
        if (i < copy.state.parts.size())
        {
            m_pool.give_back(copy.parts[i], copy.state.parts[i]);
        }
        else
        {
            destroy_actor(copy.parts[i].actor);
        }
    }
    copy.parts.clear();
    copy.spawned = false;
    copy.puppet = FWeakObjectPtr();
}

void ToolCarry::remove(core::PlayerId id)
{
    const auto it = m_copies.find(id);
    if (it != m_copies.end())
    {
        clear_parts(it->second);
        m_copies.erase(it);
    }
    m_body.stop(id);
}

} // namespace gsscoop::game
