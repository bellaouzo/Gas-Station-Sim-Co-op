// The sending side of ItemShare: what this machine's player picks up, carries, drops and puts away,
// reported to the other players.
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "ItemShare.h"

#include <format>
#include <string>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "items";

const char* phase_verb(core::ItemPhase phase)
{
    switch (phase)
    {
    case core::ItemPhase::Held:
        return "picked up";
    case core::ItemPhase::Moving:
        return "dropped or thrown";
    default:
        return "came to rest";
    }
}

std::string where(const core::Vec3& v)
{
    return std::format("({:.0f}, {:.0f}, {:.0f})", v.x, v.y, v.z);
}

} // namespace

void ItemShare::report(SyncContext& ctx, OwnedItem& item)
{
    if (item.done)
    {
        return;
    }
    if (item.id == core::k_no_entity)
    {
        report_new(ctx, item);
        return;
    }
    if (item.gone)
    {
        if (!host())
        {
            ctx.out.to_host(core::ItemGoneMsg{item.id});
        }
        else if (m_table.remove_by(m_local, item.id))
        {
            ctx.out.broadcast(core::ItemGoneMsg{item.id});
        }
        m_replicas.forget(item.id);
        log_info(k_system, std::format("item {} ({}) is gone: put on a shelf or destroyed", item.id,
                                       short_class_name(item.item_class)));
        item.done = true;
        return;
    }
    if (item.reported != item.phase)
    {
        report_phase(ctx, item);
    }
}

void ItemShare::report_new(SyncContext& ctx, OwnedItem& item)
{
    if (item.token != 0)
    {
        return; // waiting for the host's id
    }
    if (item.gone)
    {
        item.done = true; // put back before anyone heard of it
        return;
    }
    const std::string name = short_class_name(item.item_class);
    const std::string from = item.from_world ? std::format("lying at {}", where(item.origin)) : "from a shelf or stock";
    if (!host())
    {
        // The player id in the top byte keeps tokens unique across clients.
        item.token = (std::uint32_t{m_local} << 24) | (++m_next_token & 0xFFFFFFu);
        ctx.out.to_host(core::ItemAnnounceMsg{item.token, item.item_class, item.pose.pos, item.pose.rot,
                                              item.from_world, item.origin});
        log_info(k_system, std::format("picked up a {} ({}); asking the host for its id", name, from));
        return;
    }
    item.id = m_entities->allocate_id();
    m_table.put(item.id,
                core::ItemRecord{item.item_class, item.pose.pos, item.pose.rot, m_local, core::ItemPhase::Held});
    m_replicas.bind(item.id, item.actor.Get());
    if (item.from_world)
    {
        m_origins[item.id] = Origin{item.item_class, item.origin, m_now};
    }
    ctx.out.broadcast(spawn_msg(item.id, 0, item.from_world, item.origin));
    item.reported = core::ItemPhase::Held;
    item.confirmed = true;
    log_info(k_system, std::format("item {} ({}, {}) picked up", item.id, name, from));
}

void ItemShare::report_phase(SyncContext& ctx, OwnedItem& item)
{
    if (item.phase == core::ItemPhase::Held)
    {
        m_replicas.taken_over(item.id);
    }
    const core::Pose& pose = item.pose;
    if (host())
    {
        const auto verdict = m_table.update(m_local, item.id, item.phase, pose.pos, pose.rot);
        if (verdict == core::ItemVerdict::Unknown)
        {
            item.id = core::k_no_entity; // registered again as a new item next tick
            return;
        }
        if (verdict == core::ItemVerdict::Refused)
        {
            log_info(k_system,
                     std::format("player {} has item {}; let go of it", m_table.find(item.id)->owner, item.id));
            m_held.drop(item, m_pawn.Get());
            m_replicas.taken_over(item.id);
            show(item.id);
            return;
        }
        ctx.out.broadcast(m_table.state_msg(item.id));
    }
    else
    {
        ctx.out.to_host(core::ItemUpdateMsg{item.id, item.phase, pose.pos, pose.rot});
    }
    item.reported = item.phase;
    log_info(k_system, std::format("item {} ({}) {} at {}", item.id, short_class_name(item.item_class),
                                   phase_verb(item.phase), where(pose.pos)));
    if (item.phase == core::ItemPhase::Resting)
    {
        item.done = true;
    }
}

void ItemShare::send_poses(SyncContext& ctx, double now)
{
    if (m_held.owned().empty() || m_send.waiting(now))
    {
        return;
    }
    m_send.wait(now);
    core::ItemTransformsMsg msg{m_local, m_seq + 1, now, {}};
    for (auto& item : m_held.owned())
    {
        if (msg.poses.size() >= core::k_max_item_poses)
        {
            break;
        }
        if (item.done || item.gone || item.id == core::k_no_entity || item.phase == core::ItemPhase::Resting)
        {
            continue;
        }
        if (item.gate.due(now, 0.0, item.pose.pos, item.pose.rot))
        {
            msg.poses.push_back(core::ItemPose{item.id, item.pose.pos, item.pose.rot});
        }
    }
    if (msg.poses.empty())
    {
        return;
    }
    ++m_seq;
    if (host())
    {
        ctx.out.broadcast(msg, core::Channel::Unreliable);
    }
    else
    {
        ctx.out.to_host(msg, core::Channel::Unreliable);
    }
}

} // namespace gsscoop::game
