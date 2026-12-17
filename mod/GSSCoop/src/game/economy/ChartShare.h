#pragma once
#include "ChartForwarding.h"
#include "core/Every.h"
#include "core/sync/ChartSync.h"
#include "EconomyChart.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::game
{

// The PC economy charts are the host's (docs/systems/stats.md). The host sends each chart entry that
// changed, and a joiner the whole history a bit at a time; clients write the host's entries over their own
// and send what their own game added, which the host counts in its chart.
class ChartShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    void before_replay(SyncContext& ctx) override;
    void after_replay(SyncContext& ctx) override;
    std::string dump() const override;

  private:
    void host_poll(SyncContext& ctx, RC::Unreal::UObject* economy);
    void send_joiners(SyncContext& ctx, RC::Unreal::UObject* economy);
    // bytes sent; to everyone without a player
    std::size_t send_entry(SyncContext& ctx, RC::Unreal::UObject* economy, const std::string& key,
                           std::optional<core::PlayerId> to);
    std::optional<core::ChartScan> read(RC::Unreal::UObject* economy);
    core::LongList<std::string> listed_keys(const core::ChartScan& scan);
    void client_poll(SyncContext& ctx, RC::Unreal::UObject* economy);
    void write_host_entries(RC::Unreal::UObject* economy, const core::ChartReplica::Plan& plan);
    void on_keys(const core::EconomyDayKeysMsg& m);
    void on_part(const core::EconomyDayMsg& m);

    EconomyChart m_chart;
    core::ChartSource m_source;
    core::ChartReplica m_replica;
    ChartForwarding m_adds;
    core::Every m_poll{1.0};
    core::Every m_join_pace{0.25};
    std::optional<std::uint64_t> m_stamp;                        // EconomyChart::stamp at the last poll
    bool m_changed{true};                                        // the host's entries changed since the last poll
    std::map<core::PlayerId, std::deque<std::string>> m_joiners; // host: entries still to send
    std::size_t m_sent{};
    std::size_t m_written{};
    bool m_synced{};
    bool m_scan_warned{};
    bool m_key_warned{};
    bool m_long_warned{};
    bool m_write_warned{};
};

} // namespace gsscoop::game
