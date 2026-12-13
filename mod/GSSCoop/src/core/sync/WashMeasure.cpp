#include "WashMeasure.h"

#include "core/protocol/CarWashMessages.h"

namespace gsscoop::core
{

void WashMeasure::stroked(NetId car, double now)
{
    if (car == k_no_entity)
    {
        return;
    }
    // A car's first measure waits an interval from its first stroke.
    m_cars.try_emplace(car, Car{false, now}).first->second.stroked = true;
}

std::vector<NetId> WashMeasure::waiting() const
{
    std::vector<NetId> out;
    for (const auto& [car, state] : m_cars)
    {
        if (state.stroked)
        {
            out.push_back(car);
        }
    }
    return out;
}

bool WashMeasure::due(NetId car, std::uint8_t percent, double now)
{
    const auto it = m_cars.find(car);
    if (it == m_cars.end() || !it->second.stroked)
    {
        return false;
    }
    if (percent >= k_wash_full)
    {
        it->second.stroked = false;
        return false;
    }
    if (now - it->second.measured_at < (percent >= k_close_percent ? k_close_interval : k_interval))
    {
        return false;
    }
    it->second.stroked = false;
    it->second.measured_at = now;
    return true;
}

} // namespace gsscoop::core
