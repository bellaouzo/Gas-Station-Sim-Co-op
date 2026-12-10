#pragma once
// Trash bin fill (docs/systems/maintenance.md, "Implemented: trash bins"). The host owns every bin's
// capacity; a client reports its player's throws and puts its bins back to the host's values.
#include "core/protocol/ActionMessages.h"
#include "core/Types.h"

#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace gsscoop::core
{

// A client asks the host to empty a bin into its player's trash bag; the entity is the bin.
inline constexpr ActionId k_action_bin_empty = 100;

struct BinLevel
{
    float capacity{};
    bool full{};
};

bool same_level(const BinLevel& a, const BinLevel& b);

class BinSync
{
  public:
    void clear();

    // Host: the bins whose level is not the one last sent, which now count as sent.
    std::vector<std::pair<NetId, BinLevel>> changed(const std::map<NetId, BinLevel>& levels);
    // Host: send this bin on the next change() call even if it looks unchanged.
    void resend(NetId bin) { m_sent.erase(bin); }

    // Client: the host's level arrived.
    void on_host(NetId bin, BinLevel level, double now);
    std::optional<BinLevel> host_level(NetId bin) const;
    // Client: its player filled the bin and the host's answer is on the way.
    void reported(NetId bin, double now);
    // Client: the host's level when the local one has differed from it for grace seconds, counted from
    // the last host level or report. The wait starts again after it is returned.
    std::optional<BinLevel> drift(NetId bin, BinLevel local, double now, double grace);

  private:
    struct Remote
    {
        BinLevel level;
        double quiet_from{};
        std::optional<double> differs_from;
    };

    std::map<NetId, BinLevel> m_sent;
    std::map<NetId, Remote> m_host;
};

} // namespace gsscoop::core
