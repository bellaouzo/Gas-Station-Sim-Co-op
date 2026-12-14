// The part of ItemShare that handles item messages from other players, and the items a returning player
// gets back.
#include "core/protocol/ItemMessages.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "ItemActors.h"
#include "ItemShare.h"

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

const char* owner_text(core::ItemPhase phase)
{
    return phase == core::ItemPhase::Held ? "held by" : "moved by";
}

} // namespace

void ItemShare::routes(SyncRouter& router)
{
    router.on<core::ItemAnnounceMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::ItemAnnounceMsg& m) { on_announce(ctx, from, m); });
    router.on<core::ItemUpdateMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::ItemUpdateMsg& m) { on_update(ctx, from, m); });
    router.on<core::ItemSpawnMsg>([this](SyncContext&, core::PlayerId, const core::ItemSpawnMsg& m) { on_spawn(m); });
    router.on<core::ItemStateMsg>([this](SyncContext&, core::PlayerId, const core::ItemStateMsg& m) { on_state(m); });
    // On a client, the host relays every player's poses and names the player in them.
    router.on<core::ItemTransformsMsg>([this](SyncContext& ctx, core::PlayerId from, const core::ItemTransformsMsg& m) {
        on_transforms(ctx, ctx.role == core::Role::Host ? from : m.sender, m);
    });
    router.on<core::ItemGoneMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::ItemGoneMsg& m) { on_gone(ctx, from, m.id); });
}

void ItemShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    const auto snapshot = m_table.snapshot();
    for (const auto& spawn : snapshot)
    {
        ctx.out.to_player(id, spawn);
    }
    if (!snapshot.empty())
    {
        log_info(k_system, std::format("sent player {} {} shared item(s)", id, snapshot.size()));
    }
}

void ItemShare::on_left(SyncContext& ctx, core::PlayerId id)
{
    const double now = ctx.now;
    if (!m_running || ctx.role != core::Role::Host)
    {
        return;
    }
    for (const core::NetId item : m_table.hand_over(id, m_local))
    {
        const core::ItemRecord* r = m_table.find(item);
        UObject* actor = m_replicas.actor(item);
        if (!actor && r)
        {
            actor = m_replicas.spawn_copy(static_cast<UWorld*>(m_world.Get()), item, *r);
        }
        if (actor)
        {
            m_replicas.taken_over(item);
            m_held.adopt(item, actor, now);
        }
        else if (r)
        {
            m_table.update(m_local, item, core::ItemPhase::Resting, r->pos, r->rot);
        }
        ctx.out.broadcast(m_table.state_msg(item));
        log_info(k_system, std::format("player {} left with item {}; it falls here and lies where it lands", id, item));
    }
}

std::vector<core::NetId> ItemShare::held_by(core::PlayerId id) const
{
    std::vector<core::NetId> out;
    for (const core::NetId item : m_table.ids())
    {
        const core::ItemRecord* r = m_table.find(item);
        if (r && r->owner == id && r->phase == core::ItemPhase::Held)
        {
            out.push_back(item);
        }
    }
    return out;
}

std::optional<std::string> ItemShare::left_with_host(core::NetId id) const
{
    const core::ItemRecord* r = m_running && host() ? m_table.find(id) : nullptr;
    if (!r || r->owner != core::k_host_player || r->phase == core::ItemPhase::Held)
    {
        return std::nullopt;
    }
    return r->item_class;
}

std::optional<bool> ItemShare::pick_up(core::NetId id, UObject* pawn)
{
    UObject* actor = m_running ? m_replicas.actor(id) : nullptr;
    if (!pawn || !item_exists(actor))
    {
        return std::nullopt;
    }
    auto** hand = pawn->GetValuePtrByPropertyNameInChain<UObject*>(STR("HandleActor"));
    if (!hand || *hand || m_table.held_by_other(id, m_local))
    {
        return false;
    }
    // What a click on a lying product runs (docs/systems/interaction.md, flow J).
    FunctionCall interact(actor, STR("SimpleInteraction"));
    if (!interact.set<UObject*>("Pawn", pawn) || !interact.invoke())
    {
        return false;
    }
    return m_held.actors().in_hand(pawn) == actor;
}

void ItemShare::on_announce(SyncContext& ctx, core::PlayerId from, const core::ItemAnnounceMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    if (msg.from_world)
    {
        if (const core::NetId twin = twin_of(msg); twin != core::k_no_entity)
        {
            claim_twin(ctx, from, twin, msg);
            return;
        }
    }
    const core::NetId id = m_entities->allocate_id();
    const core::ItemRecord record{msg.item_class, msg.pos, msg.rot, from, core::ItemPhase::Held};
    m_table.put(id, record);
    if (msg.from_world)
    {
        m_origins[id] = Origin{msg.item_class, msg.origin, m_now};
    }
    make_copy(id, record, msg.from_world, msg.origin);
    show(id);
    ctx.out.broadcast(spawn_msg(id, msg.token, msg.from_world, msg.origin));
    log_info(k_system, std::format("item {} ({}) picked up by player {}{}", id, short_class_name(msg.item_class), from,
                                   m_replicas.actor(id) ? "" : "; no copy of it here"));
}

core::NetId ItemShare::twin_of(const core::ItemAnnounceMsg& msg) const
{
    for (const auto& [id, origin] : m_origins)
    {
        const float d =
            std::hypot(origin.pos.x - msg.origin.x, origin.pos.y - msg.origin.y, origin.pos.z - msg.origin.z);
        if (origin.item_class == msg.item_class && d <= k_origin_tolerance_cm && m_table.find(id))
        {
            return id;
        }
    }
    return core::k_no_entity;
}

void ItemShare::claim_twin(SyncContext& ctx, core::PlayerId from, core::NetId id, const core::ItemAnnounceMsg& msg)
{
    // Two players grabbed the same lying item at once. The later one gets the id of the first.
    const auto verdict = m_table.update(from, id, core::ItemPhase::Held, msg.pos, msg.rot);
    ctx.out.to_player(from, spawn_msg(id, msg.token, false, msg.origin));
    if (verdict != core::ItemVerdict::Accepted)
    {
        log_info(k_system,
                 std::format("player {} grabbed item {} too, but player {} has it", from, id, m_table.find(id)->owner));
        return;
    }
    ctx.out.broadcast(m_table.state_msg(id));
    if (m_held.find(id))
    {
        lose(id, from);
    }
    show(id);
}

void ItemShare::on_update(SyncContext& ctx, core::PlayerId from, const core::ItemUpdateMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const auto verdict = m_table.update(from, msg.id, msg.phase, msg.pos, msg.rot);
    if (verdict == core::ItemVerdict::Unknown)
    {
        log_info(k_system, std::format("player {} reported item {}, which no longer exists here", from, msg.id));
        ctx.out.to_player(from, core::ItemGoneMsg{msg.id});
        return;
    }
    if (verdict == core::ItemVerdict::Refused)
    {
        const core::ItemRecord* r = m_table.find(msg.id);
        log_info(k_system, std::format("player {} can't have item {}: player {} has it", from, msg.id, r->owner));
        ctx.out.to_player(from, m_table.state_msg(msg.id, true));
        return;
    }
    ctx.out.broadcast(m_table.state_msg(msg.id));
    if (m_held.find(msg.id))
    {
        lose(msg.id, from); // caught while it was still flying here
    }
    show(msg.id);
    log_info(k_system, std::format("player {} {} item {} at ({:.0f}, {:.0f}, {:.0f})", from,
                                   msg.phase == core::ItemPhase::Held     ? "picked up"
                                   : msg.phase == core::ItemPhase::Moving ? "dropped or threw"
                                                                          : "left at rest",
                                   msg.id, msg.pos.x, msg.pos.y, msg.pos.z));
}

void ItemShare::on_spawn(const core::ItemSpawnMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::ItemRecord record{msg.item_class, msg.pos, msg.rot, msg.owner, msg.phase};
    m_table.put(msg.id, record);
    OwnedItem* mine = msg.token != 0 ? m_held.find_token(msg.token) : nullptr;
    if (mine)
    {
        mine->id = msg.id;
        if (UObject* other = m_replicas.actor(msg.id); other && other != mine->actor.Get())
        {
            m_replicas.destroy(msg.id); // spawned for the first player's grab of this same item
        }
        m_replicas.bind(msg.id, mine->actor.Get());
        if (msg.owner == m_local)
        {
            mine->reported = core::ItemPhase::Held;
            mine->confirmed = true;
            log_info(k_system, std::format("the host named your {} item {}", short_class_name(msg.item_class), msg.id));
            return;
        }
        lose(msg.id, msg.owner);
        show(msg.id);
        return;
    }
    if (!m_replicas.actor(msg.id))
    {
        make_copy(msg.id, record, msg.from_world, msg.origin);
    }
    show(msg.id);
    const std::string state = msg.owner == core::k_no_player
                                  ? std::format("lying at ({:.0f}, {:.0f}, {:.0f})", msg.pos.x, msg.pos.y, msg.pos.z)
                                  : std::format("{} player {}", owner_text(msg.phase), msg.owner);
    log_info(k_system, std::format("host item {} ({}) {}{}", msg.id, short_class_name(msg.item_class), state,
                                   m_replicas.actor(msg.id) ? "" : "; no copy of it here"));
}

void ItemShare::on_state(const core::ItemStateMsg& msg)
{
    if (!m_running || !m_table.find(msg.id))
    {
        return;
    }
    m_table.set_state(msg);
    if (OwnedItem* mine = m_held.find(msg.id))
    {
        if (msg.owner == m_local)
        {
            mine->confirmed = true;
            return;
        }
        if (!msg.refused && !mine->confirmed)
        {
            return; // sent before the host had this player's pickup
        }
        lose(msg.id, msg.owner);
    }
    show(msg.id);
}

void ItemShare::on_transforms(SyncContext& ctx, core::PlayerId from, const core::ItemTransformsMsg& msg)
{
    const double now = ctx.now;
    if (!m_running || from == m_local || from == core::k_no_player)
    {
        return;
    }
    core::ItemTransformsMsg relay{from, msg.seq, msg.time, {}};
    for (const auto& pose : msg.poses)
    {
        const core::ItemRecord* r = m_table.find(pose.id);
        const bool theirs = host() ? m_table.move(from, pose.id, pose.pos, pose.rot) : r && r->owner == from;
        if (!theirs || m_held.find(pose.id))
        {
            continue;
        }
        m_replicas.push(pose.id, pose, msg.seq, msg.time, now);
        relay.poses.push_back(pose);
    }
    if (host() && !relay.poses.empty())
    {
        ctx.out.broadcast_except(from, relay, core::Channel::Unreliable);
    }
}

void ItemShare::on_gone(SyncContext& ctx, core::PlayerId from, core::NetId id)
{
    if (!m_running)
    {
        return;
    }
    if (host())
    {
        if (!m_table.remove_by(from, id))
        {
            return;
        }
        m_replicas.destroy(id);
        ctx.out.broadcast(core::ItemGoneMsg{id});
        log_info(k_system, std::format("player {} put away item {}", from, id));
        return;
    }
    m_table.remove(id);
    if (OwnedItem* mine = m_held.find(id))
    {
        // The host lost track of it while this player has it: it is announced again as a new item.
        m_replicas.forget(id);
        mine->id = core::k_no_entity;
        mine->token = 0;
        mine->reported.reset();
        mine->confirmed = false;
        mine->from_world = false;
        log_info(k_system, std::format("the host no longer knows item {}; announcing it again", id));
        return;
    }
    m_replicas.destroy(id);
    log_info(k_system, std::format("item {} is gone", id));
}

} // namespace gsscoop::game
