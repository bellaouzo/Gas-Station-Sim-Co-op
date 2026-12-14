#include "PlayerDecalShare.h"

#include "core/protocol/ActionMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "decals";

std::string where(const core::Vec3& v)
{
    return std::format("({:.0f}, {:.0f}, {:.0f})", v.x, v.y, v.z);
}

} // namespace

void PlayerDecalShare::install(HookRegistry&)
{
    m_actions.handle(core::k_action_decal_remove,
                     [this](core::PlayerId from, core::NetId id, auto) { return on_remove(from, id); });
}

void PlayerDecalShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = m_decals.check_layout(k_system);
}

void PlayerDecalShare::stop()
{
    m_running = false;
    m_table.clear();
    m_decals.clear();
    m_world = FWeakObjectPtr();
    m_local = core::k_no_player;
    m_scan.reset();
    m_removed_by_client.clear();
    m_tried.clear();
    m_unread.clear();
    m_synced = false;
    m_purge_due = false;
    m_spawned = 0;
    m_removed = 0;
}

void PlayerDecalShare::update(UWorld* world, UObject*, double now)
{
    if (!m_running)
    {
        return;
    }
    m_world = FWeakObjectPtr(world);
    m_now = now;
}

void PlayerDecalShare::tick(SyncContext& ctx)
{
    m_local = ctx.session.local_id();
    if (!m_running || m_local == core::k_no_player)
    {
        return;
    }
    m_now = ctx.now;
    for (const core::NetId id : m_removed_by_client)
    {
        ctx.out.broadcast(core::PlayerDecalGoneMsg{id});
    }
    m_removed_by_client.clear();
    if (m_scan.waiting(ctx.now) || !m_world.Get())
    {
        return;
    }
    m_scan.wait(ctx.now);
    const auto seen = m_decals.scan([this](core::EntityHandle h) { return m_table.id_of(h) != core::k_no_entity; });
    if (host())
    {
        host_scan(ctx, seen);
    }
    else
    {
        client_scan(ctx, seen);
    }
}

void PlayerDecalShare::host_scan(SyncContext& ctx, const std::vector<core::LitterSeen>& seen)
{
    for (const core::NetId id : m_table.vanished(seen))
    {
        const core::PlayerDecalLook* look = m_table.find(id);
        log_info(k_system, std::format("sticker {} ({}) was removed here; removing it for everyone", id,
                                       look ? sticker_text(*look) : "?"));
        m_table.remove(id);
        ctx.out.broadcast(core::PlayerDecalGoneMsg{id});
    }
    for (const auto& s : m_table.settled(m_table.strangers(seen), k_settled_cm))
    {
        if (m_unread.contains(s.handle))
        {
            continue;
        }
        UObject* actor = m_decals.actor(s.handle);
        const auto look = actor ? m_decals.read(actor) : std::nullopt;
        if (!look)
        {
            m_unread.insert(s.handle);
            log_warn(k_system, std::format("the {} at {} could not be read with CreateSavedDecalData; not shared",
                                           short_class_name(s.record.item_class), where(s.record.pos)));
            continue;
        }
        const core::NetId id = ctx.entities.allocate_id();
        m_table.put(id, *look);
        m_table.bind(id, s.handle);
        ctx.out.broadcast(core::PlayerDecalSpawnMsg{id, 0, *look});
        log_info(k_system, std::format("sticker {} ({}) is on the station at {}; sent to everyone", id,
                                       sticker_text(*look), where(look->actor.pos)));
    }
}

void PlayerDecalShare::client_scan(SyncContext& ctx, const std::vector<core::LitterSeen>& seen)
{
    for (const core::NetId id : m_table.vanished(seen))
    {
        report_removed(ctx, id);
    }
    client_bind(seen);
    if (m_purge_due)
    {
        purge(m_table.strangers(seen));
        m_purge_due = false;
    }
    else if (m_synced)
    {
        client_strangers(ctx, seen);
    }
}

void PlayerDecalShare::client_bind(const std::vector<core::LitterSeen>& seen)
{
    for (const core::NetId id : m_table.bind_nearby(seen, k_match_cm))
    {
        const core::PlayerDecalLook* look = m_table.find(id);
        if (!look || !m_tried.insert(id).second)
        {
            continue;
        }
        if (UObject* obj = m_decals.spawn(*look))
        {
            m_table.bind(id, handle_of(obj));
            ++m_spawned;
            log_info(k_system, std::format("the host's sticker {} ({}) made here at {}", id, sticker_text(*look),
                                           where(look->actor.pos)));
        }
        else
        {
            log_warn(k_system, std::format("the host's sticker {} ({}) could not be made here with LoadPlayerDecals",
                                           id, sticker_text(*look)));
        }
    }
}

// After joining: whatever this game has that the host's snapshot did not name was removed on the host.
void PlayerDecalShare::purge(const std::vector<core::LitterSeen>& strangers)
{
    for (const auto& s : strangers)
    {
        m_decals.destroy(s.handle);
    }
    m_removed += strangers.size();
    log_info(k_system, std::format("synced with the host: {} stickers, {} of this game's own removed", m_table.size(),
                                   strangers.size()));
}

void PlayerDecalShare::client_strangers(SyncContext& ctx, const std::vector<core::LitterSeen>& seen)
{
    for (const auto& s : m_table.due(m_table.settled(m_table.strangers(seen), k_settled_cm), ctx.now, k_stranger_grace))
    {
        if (m_unread.contains(s.handle))
        {
            continue;
        }
        UObject* actor = m_decals.actor(s.handle);
        const auto look = actor ? m_decals.read(actor) : std::nullopt;
        if (!look)
        {
            m_unread.insert(s.handle);
            log_warn(k_system, std::format("this player's {} at {} could not be read; not shared",
                                           short_class_name(s.record.item_class), where(s.record.pos)));
            continue;
        }
        const std::uint32_t token = m_table.next_token(m_local);
        m_table.expect(token, s.handle);
        ctx.out.to_host(core::PlayerDecalAnnounceMsg{token, *look});
        log_info(k_system, std::format("this player sprayed a sticker ({}) at {}; asking the host to share it",
                                       sticker_text(*look), where(look->actor.pos)));
    }
}

void PlayerDecalShare::report_removed(SyncContext& ctx, core::NetId id)
{
    const core::PlayerDecalLook* look = m_table.find(id);
    const std::string name = look ? sticker_text(*look) : "?";
    log_info(k_system, std::format("sticker {} ({}) was removed here; asking the host to remove it", id, name));
    m_table.remove(id);
    m_actions.request(ctx, core::k_action_decal_remove, id, {}, [id](const core::ActionOutcome& outcome) {
        if (outcome.status != core::ActionStatus::Accepted)
        {
            log_info(k_system, std::format("the host did not remove sticker {} (status {}); it was gone there already",
                                           id, static_cast<int>(outcome.status)));
        }
    });
}

std::string PlayerDecalShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("decals: {} stickers named, {} made here, {} of this game's own removed", m_table.size(),
                       m_spawned, m_removed);
}

} // namespace gsscoop::game
