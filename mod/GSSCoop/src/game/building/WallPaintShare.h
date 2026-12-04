#pragma once
// Wall paint (docs/systems/maintenance.md, "Implemented: wall paint"). The host owns every wall side's
// colour and durability: a client reports its player's repaints and keeps its walls at the host's values.
// Walls are shared actors (EntityRegistry), named by their level path. Game thread only.
#include "core/sync/WallPaintSync.h"
#include "game/SyncSystem.h"

#include <cstddef>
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
    // A client's wall may differ from the host's this long (its own painting on the way) before it is
    // put back, and the host's answers wait this long after the client's last repaint of that side.
    static constexpr double k_drift_grace = 3.0;

    bool host() const { return m_role == core::Role::Host; }
    void refresh_walls(SyncContext& ctx);
    core::WallSides read_sides() const;
    void host_tick(SyncContext& ctx);
    void client_tick(SyncContext& ctx);
    bool apply(core::WallSideKey key, const core::WallPaint& paint);

    void on_state(const core::WallPaintMsg& msg);                          // client
    void on_painted(core::PlayerId from, const core::WallPaintedMsg& msg); // host

    core::WallPaintSync m_sync;
    EntityRegistry* m_entities{};
    std::vector<core::NetId> m_walls;
    double m_now{};
    double m_next_poll{};
    double m_next_refresh{};
    std::size_t m_reported{};
    std::size_t m_applied{};
    std::size_t m_failed{};
};

} // namespace gsscoop::game
