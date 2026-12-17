#pragma once
// Register checkout totals (docs/systems/shop.md, "Implemented: register totals"). The host owns each
// register's products, scanned and missed totals and its checkout times. A client's checkouts of the host's
// customers count in its own game; it reports what they added and copies the host's totals. Game thread only.
#include "CashTotals.h"
#include "core/Every.h"
#include "core/protocol/RegisterMessages.h"
#include "core/sync/RegisterTotalsSync.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class RegisterTotalsShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    static constexpr double k_poll_interval = 0.2;
    // A client keeps its own totals this long after its game last added to them.
    static constexpr double k_hold = 1.0;

    void host_tick(SyncContext& ctx);
    void client_tick(SyncContext& ctx);
    const core::RegisterCounts* counts_of(core::NetId id, RC::Unreal::UObject* station, bool& fresh);
    void on_counted(SyncContext& ctx, core::PlayerId from, const core::RegisterCountedMsg& msg); // host

    struct Seen
    {
        CountsMark mark;
        core::RegisterCounts counts;
    };

    core::RegisterTotalsSync m_sync;
    std::map<core::NetId, Seen> m_seen; // each register's last reading
    core::Every m_poll{k_poll_interval};
    std::set<core::NetId> m_announced;                            // registers logged once with their first totals
    std::set<std::pair<core::PlayerId, core::NetId>> m_reporters; // host: logged once per player and register
    std::size_t m_sent{};
    std::size_t m_reports{};
    std::size_t m_applied{};
};

} // namespace gsscoop::game
