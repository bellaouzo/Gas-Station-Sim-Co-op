#pragma once
// Wall paint (docs/systems/maintenance.md, "Implemented: wall paint"). Each machine's painting runs in
// its own game and is sent once, when finished: the host broadcasts its own repaints and those clients
// report, and never sends a repaint back to the player who made it. Wear is not sent. Walls are shared
// actors (EntityRegistry), named by their level path. Game thread only.
#include "core/Every.h"
#include "core/protocol/WallMessages.h"
#include "core/sync/WallPaintSync.h"
#include "game/SyncSystem.h"
#include "Walls.h"

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace gsscoop::game
{

class WallPaintShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    static constexpr double k_poll_interval = 0.5;
    static constexpr double k_wall_refresh = 5.0;
    // A client puts a side back to the host's look after it has differed this long.
    static constexpr double k_drift_grace = 3.0;

    struct Incoming
    {
        core::PlayerId from{};
        core::WallPaint paint;
    };

    bool host() const { return m_role == core::Role::Host; }
    void refresh_walls(SyncContext& ctx);
    void refresh_painting();
    bool busy(core::WallSideKey key) const;
    const core::WallSides& read_sides();
    void drop_sides(core::NetId wall);
    void host_tick(SyncContext& ctx);
    void take_incoming(SyncContext& ctx); // host
    void client_tick(SyncContext& ctx);
    bool apply(core::WallSideKey key, const core::WallPaint& paint);

    void on_state(const core::WallPaintMsg& msg);                          // client
    void on_painted(core::PlayerId from, const core::WallPaintedMsg& msg); // host

    core::WallPaintSync m_sync;
    EntityRegistry* m_entities{};
    std::vector<core::NetId> m_walls; // sorted
    // Each wall's paint as last read, and the bytes it was read from. A wall is read again only when its
    // bytes change, so a poll of walls nobody painted builds nothing.
    std::map<core::NetId, WallPaintImage> m_images;
    core::WallSides m_sides;
    std::set<core::NetId> m_painting; // walls whose paint minigame is open here
    std::map<core::WallSideKey, Incoming> m_incoming;
    double m_now{};
    core::Every m_poll{k_poll_interval};
    core::Every m_refresh{k_wall_refresh};
    std::size_t m_sent{};
    std::size_t m_applied{};
    std::size_t m_held{};
    std::size_t m_failed{};
};

} // namespace gsscoop::game
