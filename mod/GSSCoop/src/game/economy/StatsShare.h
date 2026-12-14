#pragma once
#include "core/Every.h"
#include "core/protocol/StatMessages.h"
#include "core/sync/NativeStatWatch.h"
#include "core/sync/StatCreditBook.h"
#include "core/sync/StatsSync.h"
#include "game/players/LocalPlayer.h"
#include "game/SyncSystem.h"
#include "StatCredit.h"
#include "StationCounters.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace gsscoop::game
{

class HookCall;

// Station stats are the host's (docs/systems/stats.md). The host sends its totals; clients copy them and
// send what their own game added. A client's StatKeeper:AddValue from its own actions is repeated on the
// host's StatKeeper for its challenges, with the host's own count kept. What the host's game adds while
// applying a client's serve goes back to that client as StatCredit.
class StatsShare final : public SyncSystem, public StatCreditSink
{
  public:
    ~StatsShare() override;
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

    bool open_credit(std::vector<core::PlayerId> players, bool host_keeps) override; // host
    void close_credit() override;                                                    // host

  private:
    void on_totals(SyncContext& ctx, const core::StationTotalsMsg& m);                        // client
    void on_changes(SyncContext& ctx, core::PlayerId from, const core::StationChangesMsg& m); // host
    void on_stat_added(SyncContext& ctx, core::PlayerId from, const core::StatAddedMsg& m);   // host
    void on_stat_credit(SyncContext& ctx, const core::StatCreditMsg& m);                      // client
    void report_local(SyncContext& ctx, const core::CounterReading& local);                   // client
    void on_add_value(std::uint8_t stat, float amount);                                       // client hook
    void before_add_value(HookCall& call);                                                    // host hook
    void before_native_adds();                                                                // client hook
    void after_native_adds();                                                                 // client hook
    RC::Unreal::UObject* keeper(double now);
    void warn_no_keeper();

    StationCounters m_counters;
    core::StatsSync m_sync;
    core::StatCreditBook m_book;
    core::NativeStatWatch m_native;
    LocalPlayer m_local;
    core::Every m_poll{0.5};
    std::vector<core::StatAddedMsg> m_added;                               // client: sent on the next tick
    std::vector<std::pair<core::PlayerId, core::StatCreditMsg>> m_credits; // host: sent on the next tick
    RC::Unreal::UObject* m_credit_keeper{};  // host: its own StatKeeper, only while a credit is open
    RC::Unreal::UObject* m_watched_keeper{}; // client: its own StatKeeper, only inside a watched native
    double m_now{};
    int m_host_logic_depth{}; // client: inside a caller whose stat the host counts itself
    bool m_first_totals{true};
    bool m_keeper_warned{};
    std::size_t m_stats_forwarded{};
    std::size_t m_credited{};
    std::size_t m_changes{};
};

} // namespace gsscoop::game
