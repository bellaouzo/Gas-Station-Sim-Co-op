#pragma once
// Host: who fixed each part of the repair cars, so the stats of a finished garage job go to the players who
// did the work (docs/systems/stats.md).
#include "core/Types.h"

#include <cstddef>
#include <map>
#include <vector>

namespace gsscoop::core
{

struct GarageSplit
{
    std::vector<PlayerId> clients; // each fixed at least one part
    bool host_keeps{true};         // the host's player fixed a part, or parts are left for someone else
};

class GarageCredits
{
  public:
    // A client's fix, recorded before the host makes it.
    void fixed(NetId car, std::size_t part, PlayerId by);
    void forget(NetId car);
    // A client left: its fixes are credited to nobody.
    void drop_player(PlayerId player);
    // `parts` holds the car's k_part_* bits as the job finishes. A part the job needed that is no longer
    // broken was fixed by the client recorded for it, or else on the host. A part still broken is left to a
    // garage worker, or fails the job; either way the host keeps its count.
    GarageSplit split(NetId car, const Bytes& parts) const;
    std::size_t size() const { return m_cars.size(); }
    void clear() { m_cars.clear(); }

  private:
    std::map<NetId, std::map<std::size_t, PlayerId>> m_cars;
};

} // namespace gsscoop::core
