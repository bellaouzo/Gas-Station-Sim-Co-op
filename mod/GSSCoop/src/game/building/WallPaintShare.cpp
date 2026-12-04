#include "WallPaintShare.h"

#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "Walls.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "walls";
constexpr std::size_t k_log_each = 3;

} // namespace

void WallPaintShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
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
    m_next_poll = 0.0;
    m_next_refresh = 0.0;
    m_reported = 0;
    m_applied = 0;
    m_failed = 0;
}

void WallPaintShare::refresh_walls(SyncContext& ctx)
{
    if (ctx.now < m_next_refresh)
    {
        return;
    }
    m_next_refresh = ctx.now + k_wall_refresh;
    m_walls.clear();
    for (const core::NetId id : ctx.entities.ids())
    {
        if (is_wall(ctx.entities.actor(id)))
        {
            m_walls.push_back(id);
        }
    }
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
    if (ctx.now < m_next_poll)
    {
        return;
    }
    m_next_poll = ctx.now + k_poll_interval;
    refresh_walls(ctx);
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
    const auto changed = m_sync.changed(read_sides());
    for (const auto& [key, paint] : changed)
    {
        ctx.out.broadcast(core::WallPaintMsg{key.wall, key.side, paint});
        if (changed.size() <= k_log_each)
        {
            log_info(k_system, std::format("wall {} {} is {}; sent to everyone", key.wall, wall_side_name(key.side),
                                           paint_text(paint)));
        }
    }
    if (changed.size() > k_log_each)
    {
        log_info(k_system, std::format("{} wall sides read", changed.size()));
    }
}

void WallPaintShare::client_tick(SyncContext& ctx)
{
    const core::WallSides local = read_sides();
    for (const auto& [key, paint] : m_sync.painted(local, ctx.now))
    {
        ctx.out.to_host(core::WallPaintedMsg{key.wall, key.side, paint});
        ++m_reported;
        log_info(k_system, std::format("this player painted wall {} {}: {}; telling the host", key.wall,
                                       wall_side_name(key.side), paint_text(paint)));
    }
    for (const auto& [key, paint] : local)
    {
        if (const auto fix = m_sync.drift(key, paint, ctx.now, k_drift_grace))
        {
            if (apply(key, *fix))
            {
                log_info(k_system, std::format("wall {} {} was {} here; put back to the host's {}", key.wall,
                                               wall_side_name(key.side), paint_text(paint), paint_text(*fix)));
            }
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
    const auto all = read_sides();
    for (const auto& [key, paint] : all)
    {
        ctx.out.to_player(id, core::WallPaintMsg{key.wall, key.side, paint});
    }
    log_info(k_system, std::format("sent player {} the paint of {} wall sides", id, all.size()));
}

std::string WallPaintShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("walls: {} tracked, {} repaints reported, {} host paints applied, {} could not be applied",
                       m_walls.size(), m_reported, m_applied, m_failed);
}

} // namespace gsscoop::game
