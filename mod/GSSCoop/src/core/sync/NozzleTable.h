#pragma once
// Which other player holds each pump's nozzle, as their pose stream says (docs/systems/fuel.md).
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace gsscoop::core
{

enum class NozzleVerdict
{
    Ignored,   // late, out of order, or a release from someone who doesn't hold it
    Moved,     // from now holds the nozzle at the new pose
    Released,  // from put it back
};

class NozzleTable
{
  public:
    // The holder sends at least every PoseGate::k_keepalive, so this much silence means it is gone.
    static constexpr double k_quiet_for = 4.0;

    NozzleVerdict receive(NetId station, PlayerId from, std::uint32_t seq, bool held, double now);
    PlayerId holder(NetId station) const;
    // Stations whose holder went quiet. They count as put back.
    std::vector<NetId> expire(double now);
    // Stations the player held.
    std::vector<NetId> drop_player(PlayerId id);
    void clear();

  private:
    struct Held
    {
        PlayerId holder{k_no_player};
        double heard{};
    };

    std::map<NetId, Held> m_held;
    // Sequence numbers are per sender, and an unreliable pose can arrive after the reliable release.
    std::map<std::pair<NetId, PlayerId>, std::uint32_t> m_last_seq;
};

} // namespace gsscoop::core
