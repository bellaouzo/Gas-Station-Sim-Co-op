#include "PlacementShare.h"

#include "core/protocol/ActionMessages.h"
#include "core/Rotation.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"

#include <algorithm>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "placing";

std::string where(const core::Vec3& v)
{
    return std::format("({:.0f}, {:.0f}, {:.0f})", v.x, v.y, v.z);
}

std::string name_of(const core::PieceRecord& r)
{
    return short_class_name(r.piece_class);
}

} // namespace

void PlacementShare::install(HookRegistry&)
{
    m_actions.handle(core::k_action_place_piece,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_place(from, args); });
    m_actions.handle(core::k_action_move_piece,
                     [this](core::PlayerId from, core::NetId id, auto args) { return on_move(from, id, args); });
    m_actions.handle(core::k_action_remove_piece,
                     [this](core::PlayerId from, core::NetId id, auto) { return on_remove(from, id); });
}

void PlacementShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_running = true;
}

void PlacementShare::stop()
{
    m_running = false;
    m_table.clear();
    m_actors.clear();
    m_singletons.clear();
    m_entities = nullptr;
    m_world = FWeakObjectPtr();
    m_pawn = FWeakObjectPtr();
    m_local = core::k_no_player;
    m_scan.reset();
    m_release_scan.reset();
    m_released_at = -k_release_window;
    m_outgoing.clear();
    m_spawn_failed.clear();
    m_named = false;
    m_synced = false;
    m_settle_due = false;
    m_reported = false;
    m_hand.clear();
    m_placed = 0;
    m_moved = 0;
    m_removed = 0;
}

void PlacementShare::update(UWorld* world, UObject* pawn, double now)
{
    if (!m_running)
    {
        return;
    }
    m_world = FWeakObjectPtr(world);
    m_pawn = FWeakObjectPtr(pawn);
    m_now = now;
    if (m_actors.let_go(pawn))
    {
        m_released_at = now;
        m_scan.reset();
        m_release_scan.reset();
    }
}

UWorld* PlacementShare::world() const
{
    return static_cast<UWorld*>(m_world.Get());
}

bool PlacementShare::near_player(const core::PieceSeen& s) const
{
    UObject* pawn = m_pawn.Get();
    return pawn && distance_cm(actor_location(pawn), s.record.pos) <= k_reach_cm;
}

void PlacementShare::tick(SyncContext& ctx)
{
    m_local = ctx.session.local_id();
    if (!m_running || m_local == core::k_no_player)
    {
        return;
    }
    m_now = ctx.now;
    for (const auto& msg : m_outgoing)
    {
        ctx.out.broadcast(msg);
    }
    m_outgoing.clear();
    const bool released = ctx.now - m_released_at < k_release_window;
    if ((released ? m_release_scan : m_scan).waiting(ctx.now) || !world())
    {
        return;
    }
    m_scan.wait(ctx.now);
    m_release_scan.wait(ctx.now);
    if (!host() && !m_synced)
    {
        return;
    }
    const auto seen = m_actors.scan(world(), m_pawn.Get());
    log_scan(seen);
    if (host())
    {
        host_scan(ctx, seen);
    }
    else
    {
        client_scan(ctx, seen);
    }
}

void PlacementShare::log_scan(const std::vector<core::PieceSeen>& seen)
{
    if (!m_reported)
    {
        m_reported = true;
        for (const auto& line : m_actors.report(seen, m_pawn.Get()))
        {
            log_info(k_system, line);
        }
    }
    const std::string hand = m_actors.hand(m_pawn.Get()).value_or("");
    if (hand != m_hand)
    {
        log_info(k_system, hand.empty() ? "the player put down what it was placing" : "the player " + hand);
        m_hand = hand;
    }
}

void PlacementShare::host_scan(SyncContext& ctx, const std::vector<core::PieceSeen>& seen)
{
    for (const core::NetId id : m_table.vanished(seen))
    {
        const core::PieceRecord* r = m_table.find(id);
        if (m_table.removable(id))
        {
            log_info(k_system, std::format("{} {} was stored or removed here; removing it for everyone",
                                           r ? name_of(*r) : "piece", id));
            ctx.out.broadcast(core::PieceGoneMsg{id});
            ++m_removed;
        }
        m_table.remove(id);
    }
    for (const auto& [id, s] : m_table.moved(seen))
    {
        m_table.set_pose(id, s.record.pos, s.record.rot);
        ctx.entities.set_pos(id, s.record.pos);
        ctx.out.broadcast(core::PieceMoveMsg{id, s.record.pos, s.record.rot});
        log_info(k_system, std::format("{} {} was put down at {} ({}); sent to everyone", name_of(s.record), id,
                                       where(s.record.pos), core::turn_text(s.record.rot)));
        ++m_moved;
    }
    host_name(ctx, m_table.strangers(seen));
    if (!m_named)
    {
        m_named = true;
        const auto busy = std::count_if(seen.begin(), seen.end(), [](const auto& s) { return !s.settled; });
        log_info(k_system, std::format("sharing {} shelves and decorations ({} being placed or moved right now)",
                                       m_table.size(), busy));
    }
}

void PlacementShare::host_name(SyncContext& ctx, const std::vector<core::PieceSeen>& strangers)
{
    std::size_t named = 0;
    for (const auto& s : strangers)
    {
        if (m_table.ignored(s.handle))
        {
            continue;
        }
        const bool new_piece = m_named && !s.record.from_level;
        if (new_piece && !near_player(s))
        {
            m_table.ignore(s.handle);
            log_info(k_system, std::format("a {} appeared at {}, away from the player; not shared", name_of(s.record),
                                           where(s.record.pos)));
            continue;
        }
        UObject* actor = m_actors.actor(s.handle);
        const core::NetId id = actor ? ctx.entities.add(actor) : core::k_no_entity;
        if (id == core::k_no_entity)
        {
            continue;
        }
        m_table.put(id, s.record);
        m_table.bind(id, s.handle, core::removable(s));
        ++named;
        if (new_piece)
        {
            ctx.out.broadcast(core::piece_spawn_msg(id, s.record, 0));
            log_info(k_system, std::format("{} {} was placed here at {} ({}); sent to everyone", name_of(s.record), id,
                                           where(s.record.pos), core::turn_text(s.record.rot)));
            ++m_placed;
        }
    }
    if (m_named && named > 0)
    {
        log_verbose(k_system, std::format("{} pieces named, {} in all", named, m_table.size()));
    }
}

void PlacementShare::bind_piece(core::NetId id, core::EntityHandle handle, bool removable)
{
    m_table.bind(id, handle, removable);
    if (m_entities)
    {
        if (UObject* actor = m_actors.actor(handle))
        {
            m_entities->bind_local(id, actor);
        }
    }
}

std::string PlacementShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("placing: {} pieces named; {} placed, {} moved, {} removed", m_table.size(), m_placed, m_moved,
                       m_removed);
}

} // namespace gsscoop::game
