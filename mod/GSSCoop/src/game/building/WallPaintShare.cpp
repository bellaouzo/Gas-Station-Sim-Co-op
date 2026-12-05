#include "WallPaintShare.h"

#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "Walls.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "walls";

} // namespace

void WallPaintShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_running = check_wall_layout(k_system);
    if (!m_running)
    {
        return;
    }
    m_entities = &ctx.entities;
    if (host())
    {
        const std::size_t added = ctx.entities.track_all_of(L"CustomizationHousePart");
        log_info(k_system, std::format("sharing the paint of {} walls, doors and windows", added));
    }
}

void WallPaintShare::stop()
{
    m_running = false;
    m_sync.clear();
    m_entities = nullptr;
    m_walls.clear();
    m_painting.clear();
    m_incoming.clear();
    m_poll.reset();
    m_refresh.reset();
    m_sent = 0;
    m_applied = 0;
    m_held = 0;
    m_failed = 0;
}

void WallPaintShare::refresh_walls(SyncContext& ctx)
{
    if (m_refresh.waiting(ctx.now))
    {
        return;
    }
    m_refresh.wait(ctx.now);
    m_walls.clear();
    for (const core::NetId id : ctx.entities.ids())
    {
        if (is_wall(ctx.entities.actor(id)))
        {
            m_walls.push_back(id);
        }
    }
}

void WallPaintShare::refresh_painting()
{
    std::set<core::NetId> now;
    for (UObject* wall : walls_being_painted())
    {
        if (const core::NetId id = m_entities->id_of(wall); id != core::k_no_entity)
        {
            now.insert(id);
        }
    }
    for (const core::NetId id : now)
    {
        if (!m_painting.contains(id))
        {
            log_info(k_system, std::format("this player started painting wall {}", id));
        }
    }
    for (const core::NetId id : m_painting)
    {
        if (!now.contains(id))
        {
            log_info(k_system, std::format("this player stopped painting wall {}", id));
        }
    }
    m_painting = std::move(now);
}

bool WallPaintShare::busy(core::WallSideKey key) const
{
    return m_painting.contains(key.wall) || m_sync.pending(key);
}

core::WallSides WallPaintShare::read_sides() const
{
    core::WallSides out;
    for (const core::NetId id : m_walls)
    {
        UObject* wall = m_entities ? m_entities->actor(id) : nullptr;
        if (!is_wall(wall))
        {
            continue;
        }
        for (auto& [side, paint] : wall_paint(wall))
        {
            out.emplace(core::WallSideKey{id, side}, std::move(paint));
        }
    }
    return out;
}

void WallPaintShare::tick(SyncContext& ctx)
{
    if (!m_running || ctx.session.local_id() == core::k_no_player)
    {
        return;
    }
    m_now = ctx.now;
    if (m_poll.waiting(ctx.now))
    {
        return;
    }
    m_poll.wait(ctx.now);
    refresh_walls(ctx);
    refresh_painting();
    if (host())
    {
        host_tick(ctx);
    }
    else
    {
        client_tick(ctx);
    }
}

void WallPaintShare::host_tick(SyncContext& ctx)
{
    for (const auto& [key, paint] : m_sync.finished(read_sides(), ctx.now, m_painting))
    {
        ctx.out.broadcast(core::WallPaintMsg{key.wall, key.side, paint});
        ++m_sent;
        log_info(k_system, std::format("this player painted wall {} {}: {}; sent to everyone", key.wall,
                                       wall_side_name(key.side), paint_text(paint)));
    }
    take_incoming(ctx);
}

void WallPaintShare::client_tick(SyncContext& ctx)
{
    const core::WallSides local = read_sides();
    for (const auto& [key, paint] : m_sync.finished(local, ctx.now, m_painting))
    {
        ctx.out.to_host(core::WallPaintedMsg{key.wall, key.side, paint});
        m_sync.on_host(key, paint, ctx.now); // the host takes it, and won't send it back
        ++m_sent;
        log_info(k_system, std::format("this player painted wall {} {}: {}; telling the host", key.wall,
                                       wall_side_name(key.side), paint_text(paint)));
    }
    for (const auto& [key, paint] : local)
    {
        const auto fix = m_sync.drift(key, paint, ctx.now, k_drift_grace, m_painting.contains(key.wall));
        if (fix && apply(key, *fix))
        {
            log_info(k_system, std::format("wall {} {} was {} here; put back to the host's {}", key.wall,
                                           wall_side_name(key.side), paint_text(paint), paint_text(*fix)));
        }
    }
}

void WallPaintShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    refresh_walls(ctx);
    std::size_t sent = 0;
    for (const auto& [key, paint] : read_sides())
    {
        if (!m_sync.pending(key)) // a repaint going on goes to everyone when it is finished
        {
            ctx.out.to_player(id, core::WallPaintMsg{key.wall, key.side, paint});
            ++sent;
        }
    }
    log_info(k_system, std::format("sent player {} the paint of {} wall sides", id, sent));
}

std::string WallPaintShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("walls: {} tracked, {} repaints sent, {} applied, {} held while painting, {} failed",
                       m_walls.size(), m_sent, m_applied, m_held, m_failed);
}

} // namespace gsscoop::game
