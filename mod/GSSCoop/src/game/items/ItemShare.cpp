#include "ItemShare.h"

#include "common/Platform.h"
#include "core/Version.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "ItemActors.h"

#include <cmath>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "items";
constexpr double k_origin_memory = 5.0;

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

void ItemShare::install(HookRegistry& hooks)
{
    m_held.install(hooks);
    // Natives, so the hook also sees the calls Blueprints make.
    for (const char* path : {"/Script/GSS2.Product:GetAllowInteraction", "/Script/GSS2.Item:CanBeInteractable"})
    {
        hooks.post(path, k_system, [this](HookCall& call) {
            if (refuses(call.self()))
            {
                call.set_return(false);
            }
        });
    }
}

void ItemShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_running = check_item_layout(k_system);
    m_held.start();
}

void ItemShare::stop()
{
    m_running = false;
    m_held.stop();
    m_replicas.clear(true);
    m_table.clear();
    m_origins.clear();
    m_refusal_logged.clear();
    m_respawned.clear();
    m_entities = nullptr;
    m_local = core::k_no_player;
    m_world = FWeakObjectPtr();
    m_pawn = FWeakObjectPtr();
    m_send.reset();
    m_check.reset();
    m_next_token = 0;
    m_seq = 0;
}

std::string ItemShare::unsaved() const
{
    const std::size_t n = m_running && host() ? m_table.unsettled(m_local) : 0;
    return n ? std::format("{} item{} in hand or in the air", n, n == 1 ? "" : "s") : std::string();
}

void ItemShare::update(UWorld* world, UObject* pawn, double now)
{
    if (!m_running)
    {
        return;
    }
    m_now = now;
    m_world = FWeakObjectPtr(world);
    m_pawn = FWeakObjectPtr(pawn);
    m_held.poll(pawn, now, [this](UObject* actor) { return m_replicas.id_of(actor); });
    m_replicas.update(now);
    spawn_test(world, pawn, now);
}

// GSSCOOP_ITEM_TEST=<product class path>: spawns one copy in front of the player through the normal copy path
// and logs what it looks like, then again 2 s later. For checking copies without a second player.
void ItemShare::spawn_test(UWorld* world, UObject* pawn, double now)
{
    static const std::string item_class = platform::env_var("GSSCOOP_ITEM_TEST");
    constexpr core::NetId k_test_id = 0xFFFFFF00;
    if (item_class.empty() || !pawn || m_test_step > 1)
    {
        return;
    }
    if (m_test_step == 0)
    {
        m_test_at = m_test_at == 0.0 ? now + 5.0 : m_test_at;
        if (now < m_test_at)
        {
            return;
        }
        core::Pose at = item_pose(pawn);
        const float yaw = at.rot.yaw * 3.14159265f / 180.f;
        at.pos.x += 150.f * std::cos(yaw);
        at.pos.y += 150.f * std::sin(yaw);
        core::ItemRecord record;
        record.item_class = item_class;
        record.pos = at.pos;
        UObject* copy = m_replicas.spawn_copy(world, k_test_id, record);
        log_info(k_system, copy ? "test copy spawned; left loose so a pickup takes the normal path"
                                : "test copy failed to spawn");
        m_test_actor = FWeakObjectPtr(copy);
        m_replicas.forget(k_test_id);
        m_test_step = 1;
        m_test_at = now + 2.0;
        return;
    }
    if (now >= m_test_at)
    {
        UObject* copy = m_test_actor.Get();
        log_info(k_system, std::format("test copy 2 s later: {}", item_exists(copy) ? describe_item(copy) : "gone"));
        m_test_step = 2;
    }
}

void ItemShare::tick(SyncContext& ctx)
{
    const double now = ctx.now;
    m_local = ctx.session.local_id();
    if (!m_running || m_local == core::k_no_player)
    {
        return;
    }
    m_now = now;
    for (auto& item : m_held.owned())
    {
        report(ctx, item);
    }
    m_held.prune();
    send_poses(ctx, now);
    if (!m_check.waiting(now))
    {
        m_check.wait(now);
        check_copies(ctx);
        std::erase_if(m_origins, [&](const auto& kv) { return now - kv.second.at > k_origin_memory; });
    }
}

bool ItemShare::refuses(UObject* item)
{
    if (!m_running || m_local == core::k_no_player)
    {
        return false;
    }
    const core::NetId id = m_replicas.id_of(item);
    if (id == core::k_no_entity || !m_table.held_by_other(id, m_local))
    {
        return false;
    }
    if (m_refusal_logged.insert(id).second)
    {
        log_info(k_system, std::format("item {} is in player {}'s hands; pickup refused", id, m_table.find(id)->owner));
    }
    return true;
}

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

void ItemShare::check_copies(SyncContext& ctx)
{
    for (const core::NetId id : m_replicas.dead())
    {
        if (m_held.find(id))
        {
            continue; // its owner entry reports how it ended
        }
        const core::ItemRecord* r = m_table.find(id);
        m_replicas.forget(id);
        if (!r)
        {
            continue;
        }
        // Nothing here reports an item this machine owns once its hand entry is gone, so it is reported here.
        if (host() && (r->owner == core::k_no_player || r->owner == m_local))
        {
            log_info(k_system, std::format("item {} ({}) was destroyed in the host's game; removing it for everyone",
                                           id, short_class_name(r->item_class)));
            m_table.remove(id);
            ctx.out.broadcast(core::ItemGoneMsg{id});
        }
        else if (!host() && r->owner == m_local)
        {
            log_info(k_system, std::format("item {} ({}) was destroyed in this game; telling the host", id,
                                           short_class_name(r->item_class)));
            m_table.remove(id);
            ctx.out.to_host(core::ItemGoneMsg{id});
        }
        else if (m_respawned.insert(id).second)
        {
            show(id); // spawns it again, once
        }
    }
}

void ItemShare::make_copy(core::NetId id, const core::ItemRecord& record, bool from_world, const core::Vec3& origin)
{
    UObject* found = nullptr;
    if (from_world)
    {
        found = find_loose(record.item_class, origin, k_origin_tolerance_cm,
                           [this](UObject* a) { return m_replicas.bound(a) || m_held.moves(a); });
    }
    if (found)
    {
        m_replicas.bind(id, found);
        log_info(k_system, std::format("item {} is this game's {} lying at {}", id, short_class_name(record.item_class),
                                       where(origin)));
        return;
    }
    m_replicas.spawn_copy(static_cast<UWorld*>(m_world.Get()), id, record);
}

void ItemShare::show(core::NetId id)
{
    const core::ItemRecord* r = m_table.find(id);
    if (!r || m_held.find(id))
    {
        return;
    }
    core::ItemRecord record = *r;
    if (record.owner == m_local)
    {
        // The host still names this machine, but nothing here moves it any more.
        record.owner = core::k_no_player;
    }
    if (!m_replicas.actor(id))
    {
        m_replicas.spawn_copy(static_cast<UWorld*>(m_world.Get()), id, record);
    }
    m_replicas.show(id, record);
}

void ItemShare::lose(core::NetId id, core::PlayerId to)
{
    m_held.give_up(id, m_pawn.Get());
    m_replicas.taken_over(id);
    log_info(k_system, std::format("player {} has item {} now; let go of it here", to, id));
}

core::ItemSpawnMsg ItemShare::spawn_msg(core::NetId id, std::uint32_t token, bool from_world,
                                        const core::Vec3& origin) const
{
    const core::ItemRecord* r = m_table.find(id);
    if (!r)
    {
        return core::ItemSpawnMsg{};
    }
    return core::ItemSpawnMsg{id, r->item_class, r->pos, r->rot, r->owner, r->phase, token, from_world, origin};
}

} // namespace gsscoop::game
