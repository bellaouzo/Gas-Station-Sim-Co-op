#include "LitterShare.h"

#include "core/protocol/ActionMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/items/ItemShare.h"
#include "game/PlayerActions.h"
#include "Graffiti.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "litter";
// More pieces than this at once are logged as one line.
constexpr std::size_t k_log_each = 5;

std::string where(const core::Vec3& v)
{
    return std::format("({:.0f}, {:.0f}, {:.0f})", v.x, v.y, v.z);
}

// How big a graffiti decal is drawn, for comparing the host's with a copy.
std::string graffiti_size(const core::LitterRecord& r)
{
    const core::LitterDecal& d = *r.decal;
    return std::format("scale ({:.2f}, {:.2f}, {:.2f}), decal scale ({:.2f}, {:.2f}, {:.2f}), size {}", r.scale.x,
                       r.scale.y, r.scale.z, d.decal_scale.x, d.decal_scale.y, d.decal_scale.z, where(d.decal_size));
}

} // namespace

void LitterShare::install(HookRegistry&)
{
    m_actions.handle(core::k_action_litter_clean,
                     [this](core::PlayerId from, core::NetId id, auto) { return on_clean(from, id); });
}

void LitterShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
}

void LitterShare::stop()
{
    m_running = false;
    m_table.clear();
    m_actors.clear();
    m_world = FWeakObjectPtr();
    m_local = core::k_no_player;
    m_scan.reset();
    m_cleaned.clear();
    m_synced = false;
    m_purge_due = false;
    m_spawned = 0;
    m_removed = 0;
}

void LitterShare::update(UWorld* world, UObject*, double now)
{
    if (!m_running)
    {
        return;
    }
    m_world = FWeakObjectPtr(world);
    m_now = now;
}

void LitterShare::tick(SyncContext& ctx)
{
    m_local = ctx.session.local_id();
    if (!m_running || m_local == core::k_no_player)
    {
        return;
    }
    m_now = ctx.now;
    for (const core::NetId id : m_cleaned)
    {
        ctx.out.broadcast(core::LitterGoneMsg{id});
    }
    m_cleaned.clear();
    if (m_scan.waiting(ctx.now) || !m_world.Get())
    {
        return;
    }
    m_scan.wait(ctx.now);
    auto seen = m_actors.scan([this](core::EntityHandle h) { return m_table.id_of(h) != core::k_no_entity; });
    // A piece in a hand or in the air belongs to item sync. Named now, its copies elsewhere would be made
    // where it is at this moment and hang there, since a litter copy has no physics.
    std::erase_if(seen, [this](const core::LitterSeen& s) {
        return m_table.id_of(s.handle) == core::k_no_entity && m_items.moving(m_actors.actor(s.handle));
    });
    if (host())
    {
        host_scan(ctx, seen);
    }
    else
    {
        client_scan(ctx, seen);
    }
}

void LitterShare::host_scan(SyncContext& ctx, const std::vector<core::LitterSeen>& seen)
{
    for (const core::NetId id : m_table.vanished(seen))
    {
        const core::LitterRecord* r = m_table.find(id);
        log_info(k_system, std::format("{} {} was cleaned up or destroyed here; removing it for everyone",
                                       r ? short_class_name(r->item_class) : "piece", id));
        m_table.remove(id);
        ctx.out.broadcast(core::LitterGoneMsg{id});
    }
    const auto strangers = m_table.settled(m_table.strangers(seen), k_settled_cm);
    for (const auto& s : strangers)
    {
        const core::NetId id = ctx.entities.allocate_id();
        core::LitterRecord record = s.record;
        if (record.decal)
        {
            name_wall(s.handle, record);
        }
        m_table.put(id, record);
        m_table.bind(id, s.handle);
        ctx.out.broadcast(core::spawn_msg(id, record, 0));
        if (strangers.size() <= k_log_each || record.decal)
        {
            log_info(k_system, std::format("{} {} appeared at {}; sent to everyone",
                                           short_class_name(record.item_class), id, where(record.pos)));
        }
    }
    if (strangers.size() > k_log_each)
    {
        log_info(k_system,
                 std::format("{} pieces of trash and dirt found; {} named in all", strangers.size(), m_table.size()));
    }
}

void LitterShare::name_wall(core::EntityHandle handle, core::LitterRecord& record)
{
    core::LitterDecal& decal = *record.decal;
    if (UObject* actor = m_actors.actor(handle))
    {
        find_wall(actor, decal);
    }
    const std::string wall = decal.has_wall ? "on the wall at " + where(decal.wall_pos) : "on no wall";
    log_info(k_system, std::format("graffiti look: material {}, sort order {}{}, {}, {}", decal.array_index,
                                   decal.sort_order, decal.fake ? ", fake" : "", graffiti_size(record), wall));
}

void LitterShare::client_scan(SyncContext& ctx, const std::vector<core::LitterSeen>& seen)
{
    for (const core::NetId id : m_table.vanished(seen))
    {
        const core::LitterRecord* r = m_table.find(id);
        if (r && !core::reports_clean(*r))
        {
            log_info(k_system, std::format("fake graffiti {} went by itself; the host removes its own", id));
            m_table.remove(id);
            continue;
        }
        report_clean(ctx, id);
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

void LitterShare::client_bind(const std::vector<core::LitterSeen>& seen)
{
    auto unbound = m_table.unbound();
    if (unbound.empty())
    {
        return;
    }
    const auto matches = core::match_litter(unbound, m_table.strangers(seen), k_match_cm);
    for (const auto& m : matches)
    {
        m_table.bind(m.id, m.handle);
        unbound.erase(m.id);
    }
    std::size_t spawned = 0;
    for (const auto& [id, record] : unbound)
    {
        if (UObject* obj = m_actors.spawn(static_cast<UWorld*>(m_world.Get()), record))
        {
            m_table.bind(id, handle_of(obj));
            ++spawned;
            if (record.decal)
            {
                log_info(k_system, std::format("graffiti {} made here, {}", id, graffiti_size(litter_record(obj))));
            }
        }
    }
    m_spawned += spawned;
    if (!matches.empty() || spawned > 0)
    {
        log_info(k_system, std::format("host pieces: {} matched to this game's own, {} spawned, {} could not be made",
                                       matches.size(), spawned, unbound.size() - spawned));
    }
}

// After joining: whatever this game has that the host's snapshot did not name was cleaned up on the host.
void LitterShare::purge(const std::vector<core::LitterSeen>& strangers)
{
    std::size_t removed = 0;
    for (const auto& s : strangers)
    {
        if (s.loose)
        {
            m_actors.destroy(s.handle);
            ++removed;
        }
    }
    m_removed += removed;
    log_info(k_system, std::format("synced with the host: {} pieces of trash and dirt, {} of this game's own removed",
                                   m_table.size(), removed));
}

void LitterShare::client_strangers(SyncContext& ctx, const std::vector<core::LitterSeen>& seen)
{
    std::vector<core::LitterSeen> loose;
    for (const auto& s : m_table.strangers(seen))
    {
        // One in a hand is announced by item sync; it is named here once the host's copy turns up.
        if (s.loose)
        {
            loose.push_back(s);
        }
    }
    for (const auto& s : m_table.due(m_table.settled(loose, k_settled_cm), ctx.now, k_stranger_grace))
    {
        const std::uint32_t token = m_table.next_token(m_local);
        m_table.expect(token, s.handle);
        ctx.out.to_host(
            core::LitterAnnounceMsg{token, s.record.item_class, s.record.pos, s.record.rot, s.record.scale});
        log_info(k_system, std::format("this game made a {} at {}; asking the host to share it",
                                       short_class_name(s.record.item_class), where(s.record.pos)));
    }
}

void LitterShare::report_clean(SyncContext& ctx, core::NetId id)
{
    const core::LitterRecord* r = m_table.find(id);
    const std::string name = r ? short_class_name(r->item_class) : "piece";
    log_info(k_system, std::format("{} {} was cleaned up here; asking the host to remove it", name, id));
    m_table.remove(id);
    m_actions.request(ctx, core::k_action_litter_clean, id, {}, [id, name](const core::ActionOutcome& outcome) {
        if (outcome.status != core::ActionStatus::Accepted)
        {
            log_info(k_system, std::format("the host did not remove {} {} (status {}); it was already gone there", name,
                                           id, static_cast<int>(outcome.status)));
        }
    });
}

std::string LitterShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("litter: {} pieces named, {} spawned here, {} of this game's own removed", m_table.size(),
                       m_spawned, m_removed);
}

} // namespace gsscoop::game
