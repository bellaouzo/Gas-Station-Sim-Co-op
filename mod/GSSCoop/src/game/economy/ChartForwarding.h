#pragma once
// A client's own PC economy chart additions, sent to the host and counted in its chart there
// (docs/systems/stats.md). ChartShare owns it and calls it from its poll. Game thread only.
#include "core/sync/ChartAdds.h"
#include "EconomyChart.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <string>

namespace gsscoop::game
{

class ChartForwarding
{
  public:
    // client: sends the growth of every entry whose total moved since its base, which becomes what it
    // holds now; the replica then keeps the local entry until the host's next text for it
    void forward(SyncContext& ctx, const EconomyChart& chart, RC::Unreal::UObject* economy,
                 const core::ChartScan& local, core::ChartReplica& replica);
    // client: the host's text was written into this entry
    void written(const std::string& key, const std::string& text, const core::ChartScan& after);
    // client: what moved entries hold now becomes their base, without sending it
    void rebase(const EconomyChart& chart, RC::Unreal::UObject* economy, const core::ChartScan& local);

    // host
    void on_part(core::PlayerId from, const core::EconomyAddMsg& m, const EconomyChart& chart,
                 RC::Unreal::UObject* economy);
    void drop(core::PlayerId player) { m_inbox.drop(player); }

    void reset();
    std::string dump(core::Role role) const;

  private:
    void send(SyncContext& ctx, const std::string& key, const core::ChartDelta& delta);

    core::ChartForward m_bases;
    core::ChartAddInbox m_inbox;
    std::size_t m_sent{};
    std::size_t m_counted{};
    bool m_read_warned{};
    bool m_long_warned{};
    bool m_apply_warned{};
};

} // namespace gsscoop::game
