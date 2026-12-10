// The part of WallPaintShare that applies paint from other players.
#include "core/protocol/WallMessages.h"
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
    if (const auto now = side_paint(wall, key.side))
    {
        m_sync.seen(key, *now);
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
    // A wall not bound yet gets the host's look from the drift check later.
    if (!before || !core::worth_applying(*before, msg.paint))
    {
        return;
    }
    if (busy(key))
    {
        ++m_held;
        log_info(k_system, std::format("wall {} {} is being painted here; the host's {} waits", msg.wall,
                                       wall_side_name(msg.side), paint_text(msg.paint)));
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
    if (m_running)
    {
        m_incoming[core::WallSideKey{msg.wall, msg.side}] = Incoming{from, msg.paint};
        m_poll.reset();
    }
}

// Host: a client's finished repaints, once this player isn't painting the same side.
void WallPaintShare::take_incoming(SyncContext& ctx)
{
    for (auto it = m_incoming.begin(); it != m_incoming.end();)
    {
        const core::WallSideKey key = it->first;
        const Incoming in = it->second;
        UObject* wall = m_entities ? m_entities->actor(key.wall) : nullptr;
        const auto before = is_wall(wall) ? side_paint(wall, key.side) : std::nullopt;
        if (!before)
        {
            log_warn(k_system, std::format("player {} painted wall {} {}, which this game doesn't have", in.from,
                                           key.wall, wall_side_name(key.side)));
            it = m_incoming.erase(it);
            continue;
        }
        if (busy(key))
        {
            ++it;
            continue;
        }
        it = m_incoming.erase(it);
        if (core::worth_applying(*before, in.paint) && !apply(key, in.paint))
        {
            continue;
        }
        ctx.out.broadcast_except(in.from, core::WallPaintMsg{key.wall, key.side, in.paint}, core::Channel::Reliable);
        log_info(k_system, std::format("player {} painted wall {} {}: {} to {}; sent to the others", in.from, key.wall,
                                       wall_side_name(key.side), paint_text(*before), paint_text(in.paint)));
    }
}

} // namespace gsscoop::game
