#pragma once
#include "core/Every.h"
#include "core/protocol/FuelMessages.h"
#include "core/sync/FuelTankSync.h"
#include "FuelTank.h"
#include "game/SyncSystem.h"

#include <optional>

namespace gsscoop::game
{

// One station fuel tank for the session, owned by the host (docs/systems/fuel.md). Fills, tanker pours and
// anything else that changes it are polled: clients send their changes as deltas, the host applies them
// and broadcasts the level, which clients copy. Only the gas station tank; the airport one is not mapped.
class FuelTankShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override;

    std::optional<float> known_level() const { return m_sync.known(); }

  private:
    void on_delta(SyncContext& ctx, core::PlayerId from, const core::TankDeltaMsg& d); // host
    void on_level(SyncContext& ctx, const core::TankLevelMsg& level);                  // client
    void apply_level(SyncContext& ctx, const core::TankLevelMsg& level, const FuelTank::Reading& local);
    void broadcast(SyncContext& ctx, const FuelTank::Reading& now);

    FuelTank m_tank;
    core::FuelTankSync m_sync;
    std::optional<float> m_sent_capacity;
    std::optional<core::TankLevelMsg> m_last_host; // client: put back on a new tank object
    core::Every m_poll{0.5};
    bool m_watching{};
    bool m_resend{}; // host: a delta couldn't be applied, so the level goes out on the next poll
    bool m_first_level{true};
    bool m_mismatch_warned{};
};

} // namespace gsscoop::game
