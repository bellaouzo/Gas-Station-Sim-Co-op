// The part of LitterShare that handles messages and actions from other players.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/LitterMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "LitterShare.h"

#include <format>
#include <map>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "litter";

} // namespace

void LitterShare::routes(SyncRouter& router)
{
    router.on<core::LitterAnnounceMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::LitterAnnounceMsg& m) { on_announce(ctx, from, m); });
    router.on<core::LitterSpawnMsg>(
        [this](SyncContext&, core::PlayerId, const core::LitterSpawnMsg& m) { on_spawn(m); });
    router.on<core::LitterGoneMsg>(
        [this](SyncContext&, core::PlayerId, const core::LitterGoneMsg& m) { on_gone(m.id); });
    router.on<core::LitterSyncedMsg>(
        [this](SyncContext&, core::PlayerId, const core::LitterSyncedMsg& m) { on_synced(m); });
    router.on<core::LitterPushMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::LitterPushMsg& m) { on_push(ctx, from, m); });
}

void LitterShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    std::uint32_t sent = 0;
    for (const core::NetId piece : m_table.ids())
    {
        const auto handle = m_table.handle_of(piece);
        UObject* actor = handle ? m_actors.actor(*handle) : nullptr;
        if (actor)
        {
            // Where it lies now: it may have been carried or knocked since it appeared.
            ctx.out.to_player(id, core::spawn_msg(piece, describe_litter(actor), 0));
            ++sent;
        }
    }
    ctx.out.to_player(id, core::LitterSyncedMsg{sent});
    log_info(k_system, std::format("sent player {} {} pieces of trash and dirt", id, sent));
}

core::ActionReply LitterShare::on_clean(core::PlayerId from, core::NetId id)
{
    const core::LitterRecord* r = m_running ? m_table.find(id) : nullptr;
    if (!r)
    {
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    log_info(k_system,
             std::format("player {} cleaned up {} {}; removed here", from, short_class_name(r->item_class), id));
    if (const auto handle = m_table.handle_of(id))
    {
        m_actors.destroy(*handle);
    }
    forget(id);
    m_cleaned.push_back(id);
    return core::ActionReply{};
}

void LitterShare::on_announce(SyncContext& ctx, core::PlayerId from, const core::LitterAnnounceMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::LitterRecord record{msg.item_class, msg.pos, msg.rot, msg.scale, std::nullopt};
    const core::NetId id = ctx.entities.allocate_id();
    // Item sync may already have made a copy of it here, if the player picked it up.
    const auto seen = m_actors.scan([this](core::EntityHandle h) { return m_table.id_of(h) != core::k_no_entity; });
    const auto match =
        core::match_litter(std::map<core::NetId, core::LitterRecord>{{id, record}}, seen, k_announce_match_cm);
    core::EntityHandle handle = match.empty() ? 0 : match.front().handle;
    if (!handle)
    {
        UObject* obj = m_actors.spawn(static_cast<UWorld*>(m_world.Get()), record);
        handle = handle_of(obj);
    }
    if (!handle)
    {
        log_warn(k_system, std::format("player {}'s {} could not be made here; not shared", from,
                                       short_class_name(msg.item_class)));
        return;
    }
    m_table.put(id, record);
    m_table.bind(id, handle);
    ctx.out.broadcast(core::spawn_msg(id, record, msg.token));
    log_info(k_system, std::format("player {}'s {} is {} now ({})", from, short_class_name(msg.item_class), id,
                                   match.empty() ? "spawned here" : "this game's copy"));
}

void LitterShare::on_spawn(const core::LitterSpawnMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    m_table.put(msg.id, core::record_of(msg));
    if (msg.token == 0)
    {
        // Matched or spawned by a scan: the next tick's once the host's first list is in.
        if (m_synced)
        {
            scan_now();
        }
        return;
    }
    if (const auto handle = m_table.take_token(msg.token); handle && m_actors.actor(*handle))
    {
        m_table.bind(msg.id, *handle);
        log_info(k_system,
                 std::format("the host shares this game's {} as {}", short_class_name(msg.item_class), msg.id));
    }
}

void LitterShare::on_gone(core::NetId id)
{
    if (!m_running || !m_table.find(id))
    {
        return;
    }
    const std::string name = short_class_name(m_table.find(id)->item_class);
    if (const auto handle = m_table.handle_of(id))
    {
        m_actors.destroy(*handle);
    }
    forget(id);
    log_info(k_system, std::format("the host removed {} {}", name, id));
}

void LitterShare::on_synced(const core::LitterSyncedMsg& msg)
{
    if (!m_running || m_synced)
    {
        return;
    }
    m_synced = true;
    m_purge_due = true;
    scan_now();
    log_info(k_system,
             std::format("the host has {} pieces of trash and dirt; matching them on the next scan", msg.count));
}

} // namespace gsscoop::game
