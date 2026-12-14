#pragma once
#include "Every.h"
#include "Types.h"

#include <cstddef>
#include <vector>

namespace gsscoop::core
{

// A pass over a list of ids spread across frames instead of done in one: a pass starts at most once per
// interval, and each frame takes its share so the pass is through within spread of its start.
class Sweep
{
  public:
    constexpr Sweep(double interval, double spread) : m_every(interval), m_spread(spread) {}

    // True when a new pass is due; the caller then hands its ids to begin().
    bool due(double now) { return m_left.empty() && m_every.due(now); }
    void begin(std::vector<NetId> ids, double now);
    // This frame's share of the pass, in the order begin() got them; the first frame takes one at once.
    std::vector<NetId> take(double now);
    bool active() const { return !m_left.empty(); }
    void reset();

  private:
    Every m_every;
    double m_spread;
    std::vector<NetId> m_left; // reversed, so the next id is at the back
    std::size_t m_total{};
    double m_start{};
};

} // namespace gsscoop::core
