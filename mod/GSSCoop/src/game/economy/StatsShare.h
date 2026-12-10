#pragma once
#include "core/Every.h"
#include "core/protocol/StatMessages.h"
#include "core/sync/StatsSync.h"
#include "game/players/LocalPlayer.h"
#include "game/SyncSystem.h"
#include "StationCounters.h"

#include <cstddef>
#include <string>
#include <vector>

namespace gsscoop::game
{

// Station stats are the host's (docs/systems/stats.md). The host sends its totals; clients copy them and
// send what their own game added. A client's StatKeeper:AddValue from its own actions is repeated on the
// host's StatKeeper, which feeds the host's challenges.
class StatsShare final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    void on_totals(SyncContext& ctx, const core::StationTotalsMsg& m);                        // client
    void on_changes(SyncContext& ctx, core::PlayerId from, const core::StationChangesMsg& m); // host
    void on_stat_added(SyncContext& ctx, core::PlayerId from, const core::StatAddedMsg& m);   // host
    void report_local(SyncContext& ctx, const core::CounterReading& local);                   // client
    void on_add_value(std::uint8_t stat, float amount);                                       // client hook

    StationCounters m_counters;
    core::StatsSync m_sync;
    LocalPlayer m_local;
    core::Every m_poll{0.5};
    std::vector<core::StatAddedMsg> m_added; // client: from the hook, sent on the next tick
    int m_host_logic_depth{};                // client: inside a caller whose stat the host counts itself
    bool m_first_totals{true};
    bool m_keeper_warned{};
    std::size_t m_stats_forwarded{};
    std::size_t m_changes{};
};

} // namespace gsscoop::game
