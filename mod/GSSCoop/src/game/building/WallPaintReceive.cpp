// The part of WallPaintShare that applies paint from other players.
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "WallPaintShare.h"
#include "Walls.h"

#include <format>
#include <optional>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "walls";

std::optional<core::WallPaint> side_paint(UObject* wall, std::uint8_t side)
{
    for (auto& [s, paint] : wall_paint(wall))
    {
        if (s == side)
        {
            return paint;
        }
    }
    return std::nullopt;
}

} // namespace

void WallPaintShare::routes(SyncRouter& router)
{
    router.on<core::WallPaintMsg>([this](SyncContext&, core::PlayerId, const core::WallPaintMsg& m) { on_state(m); });
    router.on<core::WallPaintedMsg>(
        [this](SyncContext&, core::PlayerId from, const core::WallPaintedMsg& m) { on_painted(from, m); });
}

bool WallPaintShare::apply(core::WallSideKey key, const core::WallPaint& paint)
{
    UObject* wall = m_entities ? m_entities->actor(key.wall) : nullptr;
    if (!is_wall(wall))
    {
        return false;
    }
    if (!paint_wall(wall, key.side, paint))
    {
        if (m_failed++ == 0)
        {
            log_warn(k_system, std::format("could not paint wall {} {} as {} here", key.wall, wall_side_name(key.side),
                                           paint_text(paint)));
        }
        return false;
    }
    ++m_applied;
    if (!host())
    {
        if (const auto now = side_paint(wall, key.side))
        {
            m_sync.seen(key, *now);
        }
    }
    return true;
}

void WallPaintShare::on_state(const core::WallPaintMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::WallSideKey key{msg.wall, msg.side};
    m_sync.on_host(key, msg.paint, m_now);
    UObject* wall = m_entities ? m_entities->actor(msg.wall) : nullptr;
    const auto before = is_wall(wall) ? side_paint(wall, msg.side) : std::nullopt;
    // A wall not bound yet, or one this player is painting, is put right by the drift check later.
    if (!before || core::same_paint(*before, msg.paint) || !m_sync.settled(key, m_now, k_drift_grace))
    {
        return;
    }
    if (apply(key, msg.paint))
    {
        log_info(k_system, std::format("wall {} {}: {} here, the host's {}", msg.wall, wall_side_name(msg.side),
                                       paint_text(*before), paint_text(msg.paint)));
    }
}

void WallPaintShare::on_painted(core::PlayerId from, const core::WallPaintedMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    UObject* wall = m_entities ? m_entities->actor(msg.wall) : nullptr;
    const auto before = is_wall(wall) ? side_paint(wall, msg.side) : std::nullopt;
    if (!before)
    {
        log_warn(k_system, std::format("player {} painted wall {} {}, which this game doesn't have", from, msg.wall,
                                       wall_side_name(msg.side)));
        return;
    }
    if (apply({msg.wall, msg.side}, msg.paint))
    {
        m_next_poll = 0.0;
        log_info(k_system, std::format("player {} painted wall {} {}: {} to {}", from, msg.wall,
                                       wall_side_name(msg.side), paint_text(*before), paint_text(msg.paint)));
    }
}

} // namespace gsscoop::game
