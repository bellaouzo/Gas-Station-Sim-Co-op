#include "Sweep.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{

void Sweep::begin(std::vector<NetId> ids, double now)
{
    m_left.assign(ids.rbegin(), ids.rend());
    m_total = m_left.size();
    m_start = now;
}

std::vector<NetId> Sweep::take(double now)
{
    std::vector<NetId> out;
    if (m_left.empty())
    {
        return out;
    }
    const double part = m_spread > 0.0 ? std::clamp((now - m_start) / m_spread, 0.0, 1.0) : 1.0;
    const auto due = std::min(m_total, static_cast<std::size_t>(std::floor(part * static_cast<double>(m_total))) + 1);
    const std::size_t done = m_total - m_left.size();
    for (std::size_t i = done; i < due && !m_left.empty(); ++i)
    {
        out.push_back(m_left.back());
        m_left.pop_back();
    }
    return out;
}

void Sweep::reset()
{
    m_every.reset();
    m_left.clear();
    m_total = 0;
}

} // namespace gsscoop::core
