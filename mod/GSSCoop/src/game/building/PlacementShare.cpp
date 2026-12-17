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

void PlacementShare::client_scan(SyncContext& ctx, const std::vector<core::PieceSeen>& seen)
{
    for (const core::NetId id : m_table.vanished(seen))
    {
        if (m_table.removable(id))
        {
            report_remove(ctx, id);
        }
        else
        {
            m_table.remove(id);
        }
    }
    client_bind(ctx, seen);
    if (m_settle_due)
    {
        client_settle(seen);
        m_settle_due = false;
    }
    client_report(ctx, seen);
}

void PlacementShare::client_bind(SyncContext& ctx, const std::vector<core::PieceSeen>& seen)
{
    auto unbound = m_table.unbound();
    if (unbound.empty())
    {
        return;
    }
    std::size_t through_entities = 0;
    for (auto it = unbound.begin(); it != unbound.end();)
    {
        UObject* actor = ctx.entities.actor(it->first);
        const auto handle = handle_of(actor);
        if (actor && m_actors.actor(handle) && m_table.id_of(handle) == core::k_no_entity)
        {
            const core::PieceSeen s = m_actors.describe(actor, world(), m_pawn.Get());
            bind_piece(it->first, handle, core::removable(s));
            if (s.settled && !core::same_pose(it->second, s.record))
            {
                apply_pose(it->first, handle, it->second.pos, it->second.rot);
            }
            ++through_entities;
            it = unbound.erase(it);
        }
        else
        {
            ++it;
        }
    }
    const auto strangers = m_table.strangers(seen);
    const auto matches = core::match_pieces(unbound, strangers, k_match_cm);
    for (const auto& m : matches)
    {
        const core::PieceRecord& r = unbound.at(m.id);
        const auto s =
            std::find_if(strangers.begin(), strangers.end(), [&](const auto& x) { return x.handle == m.handle; });
        bind_piece(m.id, m.handle, s == strangers.end() || core::removable(*s));
        apply_pose(m.id, m.handle, r.pos, r.rot);
        unbound.erase(m.id);
    }
    std::size_t spawned = 0;
    for (const auto& [id, record] : unbound)
    {
        if (record.from_level || m_spawn_failed.contains(id))
        {
            continue; // its level brings it; the entity registry pairs it once that has loaded
        }
        if (UObject* obj = m_actors.spawn(world(), record))
        {
            bind_piece(id, handle_of(obj), true);
            apply_pose(id, handle_of(obj), record.pos, record.rot);
            ++spawned;
            log_info(k_system, std::format("{} {} spawned at {} ({}) like the host's", name_of(record), id,
                                           where(record.pos), core::turn_text(record.rot)));
        }
        else
        {
            m_spawn_failed.insert(id);
            log_warn(k_system, std::format("{} {} could not be spawned here", name_of(record), id));
        }
    }
    if (through_entities + matches.size() > 0)
    {
        log_info(k_system, std::format("host pieces: {} paired through shared actors, {} matched by place, {} spawned",
                                       through_entities, matches.size(), spawned));
    }
}

// After joining: pieces this game has that the host's list did not name stay as they are, unshared.
void PlacementShare::client_settle(const std::vector<core::PieceSeen>& seen)
{
    const auto strangers = m_table.strangers(seen);
    for (const auto& s : strangers)
    {
        m_table.ignore(s.handle);
    }
    log_info(k_system, std::format("synced with the host: {} shelves and decorations; {} of this game's own are not "
                                   "on the host and stay unshared",
                                   m_table.size(), strangers.size()));
}

void PlacementShare::client_report(SyncContext& ctx, const std::vector<core::PieceSeen>& seen)
{
    for (const auto& [id, s] : m_table.moved(seen))
    {
        report_move(ctx, id, s);
    }
    for (const auto& s : m_table.due(m_table.strangers(seen), ctx.now, k_stranger_grace))
    {
        if (near_player(s))
        {
            report_place(ctx, s);
        }
        else
        {
            m_table.ignore(s.handle);
        }
    }
    // The entity registry may drop a pairing when the host's EntityBind arrives; give it back.
    for (const core::NetId id : m_table.ids())
    {
        const auto handle = m_table.handle_of(id);
        UObject* actor = handle ? m_actors.actor(*handle) : nullptr;
        if (actor && ctx.entities.actor(id) != actor)
        {
            ctx.entities.bind_local(id, actor);
        }
    }
}

void PlacementShare::report_place(SyncContext& ctx, const core::PieceSeen& s)
{
    const std::uint32_t token = m_table.next_token(m_local);
    m_table.expect(token, s.handle);
    const std::string name = name_of(s.record);
    log_info(k_system, std::format("this game placed a {} at {} ({}); asking the host to place it", name,
                                   where(s.record.pos), core::turn_text(s.record.rot)));
    const core::EntityHandle handle = s.handle;
    m_actions.request(ctx, core::k_action_place_piece, core::k_no_entity,
                      core::encode_place(core::PlaceArgs{token, s.record.piece_class, s.record.pos, s.record.rot}),
                      [this, name, handle](const core::ActionOutcome& outcome) {
                          if (outcome.status == core::ActionStatus::Accepted)
                          {
                              return;
                          }
                          log_warn(k_system, std::format("the host did not place the {} (status {}); it is only in "
                                                         "this game",
                                                         name, static_cast<int>(outcome.status)));
                          if (outcome.status == core::ActionStatus::TimedOut)
                          {
                              m_table.forget_stranger(handle); // asked again on a later scan
                          }
                      });
}

void PlacementShare::report_move(SyncContext& ctx, core::NetId id, const core::PieceSeen& s)
{
    const core::PieceRecord before = *m_table.find(id);
    m_table.set_pose(id, s.record.pos, s.record.rot);
    log_info(k_system, std::format("{} {} was put down here at {} ({}); asking the host to move it", name_of(s.record),
                                   id, where(s.record.pos), core::turn_text(s.record.rot)));
    m_actions.request(ctx, core::k_action_move_piece, id, core::encode_move(core::MoveArgs{s.record.pos, s.record.rot}),
                      [this, id, before](const core::ActionOutcome& outcome) {
                          if (outcome.status == core::ActionStatus::Accepted || !m_running || !m_table.find(id))
                          {
                              return;
                          }
                          log_warn(k_system, std::format("the host did not move {} {} (status {}); putting it back",
                                                         name_of(before), id, static_cast<int>(outcome.status)));
                          m_table.set_pose(id, before.pos, before.rot);
                          if (const auto handle = m_table.handle_of(id))
                          {
                              apply_pose(id, *handle, before.pos, before.rot);
                          }
                      });
}

void PlacementShare::report_remove(SyncContext& ctx, core::NetId id)
{
    const core::PieceRecord* r = m_table.find(id);
    const std::string name = r ? name_of(*r) : "piece";
    log_info(k_system, std::format("{} {} was stored or removed here; asking the host to remove it", name, id));
    m_table.remove(id);
    m_actions.request(ctx, core::k_action_remove_piece, id, {}, [id, name](const core::ActionOutcome& outcome) {
        if (outcome.status != core::ActionStatus::Accepted)
        {
            log_warn(k_system, std::format("the host did not remove {} {} (status {}); it stays on the host", name, id,
                                           static_cast<int>(outcome.status)));
        }
    });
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
