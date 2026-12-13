#pragma once
// Host: car lifts a loaded save left raised with a job on them (docs/systems/garage.md). The save keeps only
// bIsLiftedUp, not who raised the lift, so the job's last fix can't end it and the car stays until a press.
#include "core/Types.h"

#include <cstddef>
#include <map>
#include <vector>

namespace gsscoop::core
{

struct LiftSeen
{
    NetId lift{k_no_entity};
    NetId car{k_no_entity};
    // up, with a car the game doesn't count as repaired, nobody recorded as raising it, no garage worker on it
    bool stranded{};
};

class LiftRestore
{
  public:
    static constexpr double k_wait = 5.0;

    // Lifts stranded for k_wait seconds in a row, each with the same car; a lift is named once per car.
    std::vector<NetId> due(const std::vector<LiftSeen>& lifts, double now);
    std::size_t size() const { return m_lifts.size(); }
    void clear() { m_lifts.clear(); }

  private:
    struct Watch
    {
        NetId car{k_no_entity};
        double since{};
        bool done{};
    };

    std::map<NetId, Watch> m_lifts;
};

} // namespace gsscoop::core
