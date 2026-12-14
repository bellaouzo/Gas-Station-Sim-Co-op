#pragma once
#include "core/Every.h"
#include "core/protocol/DigestMessages.h"
#include "core/sync/StateDigest.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace gsscoop::game
{

class BuildingShare;
class ClockShare;
class FuelTankShare;
class MoneyShare;
class ShelfShare;
class WarehouseShare;

// The host sends a digest of the shared state every few seconds (docs/systems/desync.md). A client compares it
// with its own, logs the parts that stay different and asks the host to send those again.
class DesyncCheck final : public SyncSystem
{
  public:
    // host: sends the player those parts again, as on joining
    using Resync = std::function<void(SyncContext&, core::PlayerId, std::uint8_t parts)>;

    DesyncCheck(const MoneyShare& money, ClockShare& clock, const ShelfShare& shelves, const WarehouseShare& warehouse,
                const FuelTankShare& tank, BuildingShare& building);
    void on_resync(Resync fn) { m_resync = std::move(fn); }

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override; // host
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    void dump_state(std::vector<std::string>& out, double now) const override;

  private:
    core::StateDigest gather(SyncContext& ctx);
    // client: parts with host updates that haven't reached its game yet
    std::uint8_t settling() const;
    void on_digest(SyncContext& ctx, const core::StateDigest& host);            // client
    void on_request(SyncContext& ctx, core::PlayerId from, std::uint8_t parts); // host
    void send_levels(SyncContext& ctx, core::PlayerId to);                      // host
    void on_levels(SyncContext& ctx, const core::LevelSetMsg& msg);             // client

    const MoneyShare& m_money;
    ClockShare& m_clock;
    const ShelfShare& m_shelves;
    const WarehouseShare& m_warehouse;
    const FuelTankShare& m_tank;
    BuildingShare& m_building;
    Resync m_resync;
    core::Every m_every{10.0};
    core::DesyncTracker m_tracker;
    core::ResyncLimiter m_limiter;
    std::uint32_t m_checks{};
    std::uint32_t m_requests{};
    std::string m_levels_logged; // client: the last sublevel difference logged, until they match again
};

} // namespace gsscoop::game
