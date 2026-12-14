#include "NativeStatWatch.h"

#include <cmath>

namespace gsscoop::core
{

void NativeStatWatch::begin(const StatValues& before)
{
    if (m_depth++ == 0)
    {
        m_before = before;
        m_hooked = {};
    }
}

void NativeStatWatch::on_hooked(std::uint8_t stat, float amount)
{
    if (m_depth > 0 && stat < k_stat_count && std::isfinite(amount))
    {
        m_hooked[stat] += amount;
    }
}

std::vector<StatAddedMsg> NativeStatWatch::end(const StatValues& after)
{
    std::vector<StatAddedMsg> out;
    if (m_depth == 0 || --m_depth > 0)
    {
        return out;
    }
    for (std::uint8_t stat = 0; stat < k_stat_count; ++stat)
    {
        const auto& before = m_before[stat];
        const auto& now = after[stat];
        // Station stats rise on every machine on their own, so they are never a player's to send.
        if (station_stat(stat) || !before || !now || !std::isfinite(*before) || !std::isfinite(*now))
        {
            continue;
        }
        const StatAddedMsg msg{stat, *now - *before - m_hooked[stat]};
        if (msg.amount > 0.f && msg.valid())
        {
            out.push_back(msg);
        }
    }
    m_hooked = {};
    return out;
}

void NativeStatWatch::reset()
{
    m_depth = 0;
    m_before = {};
    m_hooked = {};
}

} // namespace gsscoop::core
