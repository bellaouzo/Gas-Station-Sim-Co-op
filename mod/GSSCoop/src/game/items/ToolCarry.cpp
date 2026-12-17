#include "ToolCarry.h"

#include "common/Platform.h"
#include "game/engine/ActorRead.h"
#include "game/engine/AssetLoads.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/PuppetManager.h"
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

std::string tool_text(const core::ToolCarryMsg& msg)
{
    return std::format("{} ({} mesh{})", short_class_name(msg.tool_class), msg.parts.size(),
                       msg.parts.size() == 1 ? "" : "es");
}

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

void ToolCarry::routes(SyncRouter& router)
{
    router.on<core::ToolCarryMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::ToolCarryMsg& m) { on_carry(ctx, from, m); });
    router.on<core::ToolPoseMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::ToolPoseMsg& m) { on_pose(ctx, from, m); });
}

void ToolCarry::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    check_tool_mesh_layout(k_system); // on a mismatch hidden parts show, and single-node animations are lost
}

void ToolCarry::stop()
{
    for (auto& [id, copy] : m_copies)
    {
        clear_parts(copy);
    }
    m_copies.clear();
    m_pool.clear();
    m_board.clear();
    m_relay.clear();
    m_newest.clear();
    m_newest_full.clear();
    m_reporter.reset();
    m_local = {};
    m_local_tool = FWeakObjectPtr();
    m_local_meshes.clear();
    m_local_paths.clear();
    m_rescan_at = 0.0;
    m_pose_at = 0.0;
    m_described = 0;
    m_logged_tool.clear();
    m_pressed = false;
    m_uses = 0;
    m_use_logged = FWeakObjectPtr();
    m_hands.clear();
    m_body.clear();
    m_running = false;
}

void ToolCarry::update(UWorld* world, UObject* local_pawn, double now)
{
    if (!m_running)
    {
        return;
    }
    read_local(local_pawn, now);
    for (auto& [id, copy] : m_copies)
    {
        show(world, id, copy, now);
    }
}

void ToolCarry::read_local(UObject* pawn, double now)
{
    UObject* tool = field_object(pawn, STR("HandleActor"));
    if (!pawn || !is_tool(tool) || actor_hidden(tool))
    {
        m_local = {};
        m_local_tool = FWeakObjectPtr();
        m_local_meshes.clear();
        m_local_paths.clear();
        m_described = 0;
        m_pressed = false;
        return;
    }
    const bool new_tool = m_local_tool.Get() != tool;
    const bool rescan = new_tool || now >= m_rescan_at;
    if (new_tool)
    {
        m_local.tool_class = class_path(tool);
    }
    if (rescan)
    {
        m_local_tool = FWeakObjectPtr(tool);
        m_local_meshes = tool_meshes(tool);
        m_local_paths.assign(m_local_meshes.size(), ToolPartPaths{});
        m_rescan_at = now + k_rescan_interval;
        if (new_tool || m_described != m_local_meshes.size())
        {
            m_described = m_local_meshes.size();
            log_info(k_system, std::format("this player's {}: {}", short_class_name(m_local.tool_class),
                                           describe_tool(tool, m_local_meshes)));
        }
    }
    read_use(pawn, tool);
    // Where the tool and its meshes sit goes out at most every k_interval, so it is read no more often.
    if (!rescan && now < m_pose_at)
    {
        return;
    }
    m_pose_at = now + core::ToolReporter::k_interval;
    core::Pose at;
    read_pose(tool, at.pos, at.rot);
    m_local.grip = core::relative(view_rotation(pawn), at.rot);
    m_local.parts.clear();
    for (std::size_t i = 0; i < m_local_meshes.size(); ++i)
    {
        core::ToolPart part;
        if (read_part(m_local_meshes[i].Get(), at, m_local_paths[i], part) && part.valid())
        {
            m_local.parts.push_back(std::move(part));
        }
    }
}

// AGSSPlayerCharacter.bLMBPressed: the use button, for every tool.
void ToolCarry::read_use(UObject* pawn, UObject* tool)
{
    const bool pressed = read_bool_property(pawn, STR("bLMBPressed")).value_or(false);
    if (pressed && !m_pressed)
    {
        ++m_uses;
        if (m_use_logged.Get() != tool)
        {
            m_use_logged = FWeakObjectPtr(tool);
            log_info(k_system, std::format("this player uses the tool {}", short_class_name(m_local.tool_class)));
        }
    }
    m_pressed = pressed;
    m_local.in_use = pressed;
    m_local.uses = m_uses;
}

void ToolCarry::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    send_local(ctx);
    if (ctx.role != core::Role::Host)
    {
        return;
    }
    // A player's last move was passed on unreliable; the others get where it ended once more.
    for (const core::PlayerId player : m_relay.settled(ctx.now))
    {
        if (const core::ToolCarryMsg* last = m_board.find(player))
        {
            ctx.out.broadcast_except(player, *last, core::Channel::Reliable);
        }
    }
}

void ToolCarry::send_local(SyncContext& ctx)
{
    auto msg = m_reporter.next(m_local, ctx.now);
    if (!msg)
    {
        return;
    }
    if (msg->tool_class != m_logged_tool)
    {
        m_logged_tool = msg->tool_class;
        log_info(k_system, msg->holding() ? std::format("this player holds the tool {}", tool_text(*msg))
                                          : std::string("this player put the tool away"));
    }
    if (ctx.role == core::Role::Host)
    {
        msg->sender = ctx.session.local_id();
        m_board.set(msg->sender, *msg);
    }
    // The others already have the class and mesh paths from the ToolCarry that started this tool.
    const core::ToolPoseMsg pose = m_reporter.pose_only() ? core::pose_of(*msg) : core::ToolPoseMsg{};
    const core::MessageRef ref = m_reporter.pose_only() ? core::MessageRef(pose) : core::MessageRef(*msg);
    if (ctx.role == core::Role::Host)
    {
        ctx.out.broadcast(ref, m_reporter.channel());
    }
    else
    {
        ctx.out.to_host(ref, m_reporter.channel());
    }
}

core::PlayerId ToolCarry::holder_of(SyncContext& ctx, core::PlayerId from, core::PlayerId sender) const
{
    const core::PlayerId who = ctx.role == core::Role::Host ? from : sender;
    // A move sent just before its player left can land after the leave, and must not bring the copy back.
    if (who == core::k_no_player || who == ctx.session.local_id() || !ctx.session.has_player(who))
    {
        return core::k_no_player;
    }
    return who;
}

void ToolCarry::on_pose(SyncContext& ctx, core::PlayerId from, const core::ToolPoseMsg& msg)
{
    const core::PlayerId who = m_running ? holder_of(ctx, from, msg.sender) : core::k_no_player;
    if (who == core::k_no_player || !m_newest.newer(who, msg.seq))
    {
        return;
    }
    if (ctx.role == core::Role::Host)
    {
        core::ToolPoseMsg relay = msg;
        relay.sender = from;
        // Without the tool on the board the others can't place the pose either.
        if (m_board.move(from, relay))
        {
            ctx.out.broadcast_except(from, relay, m_relay.moving(from, ctx.now));
        }
    }
    if (const auto it = m_copies.find(who); it != m_copies.end())
    {
        core::apply_pose(it->second.state, msg);
    }
}

void ToolCarry::on_carry(SyncContext& ctx, core::PlayerId from, const core::ToolCarryMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::PlayerId who = holder_of(ctx, from, msg.sender);
    if (who == core::k_no_player || !m_newest_full.newer(who, msg.seq))
    {
        return;
    }
    m_newest.newer(who, msg.seq);
    if (ctx.role == core::Role::Host)
    {
        core::ToolCarryMsg relay = msg;
        relay.sender = from;
        const core::ToolCarryMsg* had = m_board.find(from);
        const bool event = !msg.holding() || !had || core::tool_event(*had, relay);
        const core::Channel channel = event ? m_relay.event(from) : m_relay.moving(from, ctx.now);
        m_board.set(from, relay);
        ctx.out.broadcast_except(from, relay, channel);
    }
    if (!msg.holding())
    {
        if (m_copies.contains(who))
        {
            log_info(k_system, std::format("player {} put the tool away", who));
        }
        remove(who);
        return;
    }
    Copy& copy = m_copies[who];
    if (copy.state.tool_class != msg.tool_class)
    {
        log_info(k_system, std::format("player {} holds the tool {}", who, tool_text(msg)));
        copy.use.reset();
        copy.use_logged = false;
    }
    copy.use.update(msg.in_use, msg.uses, ctx.now);
    // A new animation is given to the copy it has; only other meshes need other copies.
    if (!core::same_parts(copy.state, msg))
    {
        clear_parts(copy);
        copy.failed = false;
    }
    if (!core::same_meshes(copy.state, msg))
    {
        copy.animated = false;
    }
    copy.state = msg;
    copy.scaled = false;
}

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

void ToolCarry::on_join(SyncContext& ctx, core::PlayerId id)
{
    for (const auto& msg : m_board.snapshot())
    {
        ctx.out.to_player(id, msg);
    }
}

void ToolCarry::on_left(SyncContext&, core::PlayerId id)
{
    m_board.remove(id);
    m_relay.forget(id);
    m_newest.forget(id);
    m_newest_full.forget(id);
    remove(id);
    m_hands.forget(id);
    m_body.forget(id);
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
