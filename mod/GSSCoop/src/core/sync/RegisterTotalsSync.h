#pragma once
// Register checkout totals (docs/systems/shop.md, "Implemented: register totals"). The host owns them; a
// client reports what its own checkouts added and copies the host's totals.
#include "core/protocol/RegisterMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace gsscoop::core
{

// One register as its game holds it: the three counters and AverageTimes, one entry per checkout.
struct RegisterCounts
{
    std::int32_t products{};
    std::int32_t scanned{};
    std::int32_t failed{};
    std::vector<float> times;
};

RegisterTotalsMsg totals_of(NetId station, const RegisterCounts& counts);
bool same_totals(const RegisterTotalsMsg& a, const RegisterTotalsMsg& b);
// What `report` adds to `counts` on the host.
RegisterCounts add_counted(RegisterCounts counts, const RegisterCountedMsg& report);

class RegisterTotalsSync
{
  public:
    static constexpr float k_time_step = 0.005f;

    void clear();

    // Host: the registers whose totals are not the ones last sent, which now count as sent.
    std::vector<RegisterTotalsMsg> changed(const std::map<NetId, RegisterCounts>& now);

    // Client: the host's totals arrived.
    void on_host(const RegisterTotalsMsg& msg);
    // Client: a reading of its own register. Returns what its game added since the last known reading.
    // Nothing is reported before the host's first totals for it; that reading only sets the baseline, and
    // so does one that went down.
    std::optional<RegisterCountedMsg> observe(NetId station, const RegisterCounts& local, double now);
    // Client: the host's totals when they differ from the local ones and this game added nothing for hold
    // seconds, so its own report has had time to come back in them.
    std::optional<RegisterTotalsMsg> due(NetId station, const RegisterCounts& local, double now, double hold) const;
    // Client: the mod wrote the register; the next reading compares against this.
    void applied(NetId station, const RegisterCounts& now);

  private:
    struct Local
    {
        std::optional<RegisterCounts> known;
        std::optional<double> changed_at;
    };

    std::map<NetId, RegisterTotalsMsg> m_sent;
    std::map<NetId, RegisterTotalsMsg> m_host;
    std::map<NetId, Local> m_local;
};

} // namespace gsscoop::core
