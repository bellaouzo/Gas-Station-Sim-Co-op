// The part of PlayerDecalShare that handles messages and actions from other players.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/DecalMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "PlayerDecalShare.h"

#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "decals";

} // namespace

void PlayerDecalShare::routes(SyncRouter& router)
{
    router.on<core::PlayerDecalAnnounceMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::PlayerDecalAnnounceMsg& m) {
            on_announce(ctx, from, m);
        });
    router.on<core::PlayerDecalSpawnMsg>(
        [this](SyncContext&, core::PlayerId, const core::PlayerDecalSpawnMsg& m) { on_spawn(m); });
    router.on<core::PlayerDecalGoneMsg>(
        [this](SyncContext&, core::PlayerId, const core::PlayerDecalGoneMsg& m) { on_gone(m.id); });
    router.on<core::PlayerDecalsSyncedMsg>(
        [this](SyncContext&, core::PlayerId, const core::PlayerDecalsSyncedMsg& m) { on_synced(m); });
}

void PlayerDecalShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    std::uint32_t sent = 0;
    for (const core::NetId sticker : m_table.ids())
    {
        if (const core::PlayerDecalLook* look = m_table.find(sticker))
        {
            ctx.out.to_player(id, core::PlayerDecalSpawnMsg{sticker, 0, *look});
            ++sent;
        }
    }
    ctx.out.to_player(id, core::PlayerDecalsSyncedMsg{sent});
    log_info(k_system, std::format("sent player {} {} stickers", id, sent));
}

core::ActionReply PlayerDecalShare::on_remove(core::PlayerId from, core::NetId id)
{
    const core::PlayerDecalLook* look = m_running ? m_table.find(id) : nullptr;
    if (!look)
    {
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    log_info(k_system, std::format("player {} removed sticker {} ({}); removed here", from, id, sticker_text(*look)));
    if (const auto handle = m_table.handle_of(id))
    {
        m_decals.destroy(*handle);
    }
    m_table.remove(id);
    m_removed_by_client.push_back(id);
    return core::ActionReply{};
}

void PlayerDecalShare::on_announce(SyncContext& ctx, core::PlayerId from, const core::PlayerDecalAnnounceMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    UObject* obj = m_decals.spawn(msg.look);
    if (!obj)
    {
        log_warn(k_system, std::format("player {}'s sticker ({}) could not be made here with LoadPlayerDecals; not "
                                       "shared",
                                       from, sticker_text(msg.look)));
        return;
    }
    const core::NetId id = ctx.entities.allocate_id();
    m_table.put(id, msg.look);
    m_table.bind(id, handle_of(obj));
    ctx.out.broadcast(core::PlayerDecalSpawnMsg{id, msg.token, msg.look});
    log_info(k_system, std::format("player {}'s sticker ({}) is {} now", from, sticker_text(msg.look), id));
}

void PlayerDecalShare::on_spawn(const core::PlayerDecalSpawnMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    m_table.put(msg.id, msg.look);
    if (msg.token == 0)
    {
        return; // matched or made on the next scan
    }
    if (const auto handle = m_table.take_token(msg.token); handle && m_decals.actor(*handle))
    {
        m_table.bind(msg.id, *handle);
        log_info(k_system,
                 std::format("the host shares this player's sticker ({}) as {}", sticker_text(msg.look), msg.id));
    }
}

void PlayerDecalShare::on_gone(core::NetId id)
{
    const core::PlayerDecalLook* look = m_running ? m_table.find(id) : nullptr;
    if (!look)
    {
        return;
    }
    const std::string name = sticker_text(*look);
    if (const auto handle = m_table.handle_of(id))
    {
        m_decals.destroy(*handle);
    }
    m_table.remove(id);
    m_tried.erase(id);
    log_info(k_system, std::format("the host removed sticker {} ({})", id, name));
}

void PlayerDecalShare::on_synced(const core::PlayerDecalsSyncedMsg& msg)
{
    if (!m_running || m_synced)
    {
        return;
    }
    m_synced = true;
    m_purge_due = true;
    m_scan.reset();
    log_info(k_system, std::format("the host has {} stickers; matching them on the next scan", msg.count));
}

} // namespace gsscoop::game
