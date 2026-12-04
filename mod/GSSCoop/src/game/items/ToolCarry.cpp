#include "ToolCarry.h"

#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/PuppetManager.h"
#include "ToolMeshes.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "items";

std::string tool_text(const core::ToolCarryMsg& msg)
{
    return std::format("{} ({} mesh{})", short_class_name(msg.tool_class), msg.parts.size(),
                       msg.parts.size() == 1 ? "" : "es");
}

} // namespace

void ToolCarry::routes(SyncRouter& router)
{
    router.on<core::ToolCarryMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::ToolCarryMsg& m) { on_carry(ctx, from, m); });
}

void ToolCarry::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
}

void ToolCarry::stop()
{
    for (auto& [id, copy] : m_copies)
    {
        clear_parts(copy);
    }
    m_copies.clear();
    m_board.clear();
    m_reporter.reset();
    m_local = {};
    m_local_tool = FWeakObjectPtr();
    m_local_meshes.clear();
    m_rescan_at = 0.0;
    m_logged_tool.clear();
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
        show(world, id, copy);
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
        return;
    }
    if (m_local_tool.Get() != tool || now >= m_rescan_at)
    {
        m_local_tool = FWeakObjectPtr(tool);
        m_local_meshes = tool_meshes(tool);
        m_rescan_at = now + k_rescan_interval;
    }
    core::Pose at;
    read_pose(pawn, at.pos, at.rot);
    m_local.tool_class = class_path(tool);
    m_local.parts.clear();
    for (auto& component : m_local_meshes)
    {
        core::ToolPart part;
        if (read_part(component.Get(), at, part) && part.valid())
        {
            m_local.parts.push_back(std::move(part));
        }
    }
}

void ToolCarry::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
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
    if (ctx.role != core::Role::Host)
    {
        ctx.out.to_host(std::move(*msg));
        return;
    }
    msg->sender = ctx.session.local_id();
    m_board.set(msg->sender, *msg);
    ctx.out.broadcast(std::move(*msg));
}

void ToolCarry::on_carry(SyncContext& ctx, core::PlayerId from, const core::ToolCarryMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::PlayerId who = ctx.role == core::Role::Host ? from : msg.sender;
    if (who == core::k_no_player || who == ctx.session.local_id())
    {
        return;
    }
    if (ctx.role == core::Role::Host)
    {
        core::ToolCarryMsg relay = msg;
        relay.sender = from;
        m_board.set(from, relay);
        ctx.out.broadcast_except(from, relay, core::Channel::Reliable);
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
    }
    if (!core::same_meshes(copy.state, msg))
    {
        clear_parts(copy);
        copy.failed = false;
    }
    copy.state = msg;
    copy.placed = false;
}

void ToolCarry::show(UWorld* world, core::PlayerId id, Copy& copy)
{
    UObject* puppet = m_puppets.actor(id);
    if (!puppet)
    {
        clear_parts(copy); // shown again once the puppet is back
        return;
    }
    if (!copy.spawned && !copy.failed)
    {
        for (const auto& part : copy.state.parts)
        {
            UObject* actor = spawn_part(world, part);
            if (!actor)
            {
                copy.failed = true;
                log_warn(k_system, std::format("could not show player {}'s {}: mesh '{}' not found", id,
                                               short_class_name(copy.state.tool_class), part.mesh));
            }
            copy.parts.emplace_back(actor);
        }
        copy.spawned = true;
        copy.puppet = FWeakObjectPtr();
    }
    const bool new_puppet = copy.puppet.Get() != puppet;
    if (!new_puppet && copy.placed)
    {
        return;
    }
    for (std::size_t i = 0; i < copy.parts.size() && i < copy.state.parts.size(); ++i)
    {
        if (UObject* actor = copy.parts[i].Get())
        {
            new_puppet ? attach_part(actor, puppet, copy.state.parts[i]) : place_part(actor, copy.state.parts[i]);
        }
    }
    copy.puppet = FWeakObjectPtr(puppet);
    copy.placed = true;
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
    remove(id);
}

void ToolCarry::clear_parts(Copy& copy)
{
    for (auto& part : copy.parts)
    {
        destroy_actor(part);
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
}

} // namespace gsscoop::game
