#pragma once
// When a car's dirt is measured (docs/systems/maintenance.md, "Implemented: car wash"). A measure reads a
// render target back from the GPU and stalls the game thread, so a car is measured only after strokes
// were drawn on it since the last time, and at an interval that shortens near the finish.
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <vector>

namespace gsscoop::core
{

class WashMeasure
{
  public:
    static constexpr double k_interval = 2.0;
    // From this progress on a late measure is a late finish.
    static constexpr std::uint8_t k_close_percent = 80;
    static constexpr double k_close_interval = 1.0;

    // Strokes were drawn on the car.
    void stroked(NetId car, double now);
    // The cars with strokes drawn since their last measure.
    std::vector<NetId> waiting() const;
    // True when the car is waiting and its interval has passed; it then counts as measured. percent is
    // its progress as last measured. A car at 100 has nothing left to measure.
    bool due(NetId car, std::uint8_t percent, double now);
    void forget(NetId car) { m_cars.erase(car); }
    void reset() { m_cars.clear(); }

  private:
    struct Car
    {
        bool stroked{};
        double measured_at{};
    };

    std::map<NetId, Car> m_cars;
};

} // namespace gsscoop::core
