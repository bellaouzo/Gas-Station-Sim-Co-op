#include "StatsSync.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{

void StatsSync::reset()
{
    m_known = {};
    m_sent = {};
}

std::vector<CounterValue> StatsSync::local_changes(const CounterReading& now)
{
    std::vector<CounterValue> out;
    for (std::size_t i = 0; i < now.size(); ++i)
    {
        if (!now[i] || !std::isfinite(*now[i]))
        {
            continue;
        }
        const float value = *now[i];
        const auto known = m_known[i];
        m_known[i] = value;
        if (!known || std::fabs(value - *known) < k_epsilon)
        {
            continue;
        }
        const auto counter = static_cast<std::uint8_t>(i);
        if (k_station_counters[i].merge == StatMerge::Sum)
        {
            out.push_back({counter, value - *known});
        }
        else if (value > *known)
        {
            out.push_back({counter, value});
        }
    }
    return out;
}

void StatsSync::set_known(std::uint8_t counter, float value)
{
    if (counter < m_known.size())
    {
        m_known[counter] = value;
    }
}

std::optional<std::vector<CounterValue>> StatsSync::host_changed(const CounterReading& now)
{
    bool changed = false;
    for (std::size_t i = 0; i < now.size(); ++i)
    {
        if (now[i] && (!m_sent[i] || *m_sent[i] != *now[i]))
        {
            changed = true;
            m_sent[i] = now[i];
        }
    }
    if (!changed)
    {
        return std::nullopt;
    }
    return all(now);
}

std::vector<CounterValue> StatsSync::all(const CounterReading& now)
{
    std::vector<CounterValue> out;
    for (std::size_t i = 0; i < now.size(); ++i)
    {
        if (now[i] && std::isfinite(*now[i]))
        {
            out.push_back({static_cast<std::uint8_t>(i), *now[i]});
        }
    }
    return out;
}

std::optional<float> StatsSync::merge(std::uint8_t counter, float current, float change)
{
    if (counter >= k_station_counters.size() || !std::isfinite(change) || !std::isfinite(current))
    {
        return std::nullopt;
    }
    if (k_station_counters[counter].merge == StatMerge::Max)
    {
        if (change < 0.f || change > k_max_change)
        {
            return std::nullopt;
        }
        return std::max(current, change);
    }
    if (change == 0.f || std::fabs(change) > k_max_change)
    {
        return std::nullopt;
    }
    return current + change;
}

} // namespace gsscoop::core
