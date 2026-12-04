#include "BinSync.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

constexpr float k_capacity_step = 0.01f;

} // namespace

bool same_level(const BinLevel& a, const BinLevel& b)
{
    return a.full == b.full && std::abs(a.capacity - b.capacity) < k_capacity_step;
}

void BinSync::clear()
{
    m_sent.clear();
    m_host.clear();
}

std::vector<std::pair<NetId, BinLevel>> BinSync::changed(const std::map<NetId, BinLevel>& levels)
{
    std::vector<std::pair<NetId, BinLevel>> out;
    for (const auto& [bin, level] : levels)
    {
        auto it = m_sent.find(bin);
        if (it == m_sent.end() || !same_level(it->second, level))
        {
            m_sent[bin] = level;
            out.emplace_back(bin, level);
        }
    }
    return out;
}

void BinSync::on_host(NetId bin, BinLevel level, double now)
{
    Remote& r = m_host[bin];
    r.level = level;
    r.quiet_from = now;
    r.differs_from.reset();
}

std::optional<BinLevel> BinSync::host_level(NetId bin) const
{
    auto it = m_host.find(bin);
    return it == m_host.end() ? std::nullopt : std::optional<BinLevel>(it->second.level);
}

void BinSync::reported(NetId bin, double now)
{
    if (auto it = m_host.find(bin); it != m_host.end())
    {
        it->second.quiet_from = now;
        it->second.differs_from.reset();
    }
}

std::optional<BinLevel> BinSync::drift(NetId bin, BinLevel local, double now, double grace)
{
    auto it = m_host.find(bin);
    if (it == m_host.end())
    {
        return std::nullopt;
    }
    Remote& r = it->second;
    if (same_level(r.level, local))
    {
        r.differs_from.reset();
        return std::nullopt;
    }
    if (!r.differs_from)
    {
        r.differs_from = now;
    }
    if (now - std::max(*r.differs_from, r.quiet_from) < grace)
    {
        return std::nullopt;
    }
    r.differs_from = now;
    return r.level;
}

} // namespace gsscoop::core
