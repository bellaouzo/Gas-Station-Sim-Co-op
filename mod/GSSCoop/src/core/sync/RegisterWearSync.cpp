#include "RegisterWearSync.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{

bool same_wear(const RegisterWear& a, const RegisterWear& b)
{
    return a.critical == b.critical && std::fabs(a.current - b.current) < RegisterWearSync::k_step &&
           std::fabs(a.max - b.max) < RegisterWearSync::k_step;
}

float wear_target(float current, float delta, float max)
{
    const float wanted = std::max(current + delta, 0.f);
    return max > 0.f ? std::min(wanted, max) : wanted;
}

void RegisterWearSync::clear()
{
    m_sent.clear();
    m_host.clear();
    m_local.clear();
}

std::vector<std::pair<NetId, RegisterWear>> RegisterWearSync::changed(const std::map<NetId, RegisterWear>& now)
{
    std::vector<std::pair<NetId, RegisterWear>> out;
    for (const auto& [station, wear] : now)
    {
        auto it = m_sent.find(station);
        if (it == m_sent.end() || !same_wear(it->second, wear))
        {
            m_sent[station] = wear;
            out.emplace_back(station, wear);
        }
    }
    return out;
}

void RegisterWearSync::on_host(NetId station, const RegisterWear& wear)
{
    m_host[station] = wear;
}

std::optional<RegisterWear> RegisterWearSync::host_wear(NetId station) const
{
    auto it = m_host.find(station);
    return it == m_host.end() ? std::nullopt : std::optional<RegisterWear>(it->second);
}

std::optional<float> RegisterWearSync::observe(NetId station, float current, double now)
{
    Local& l = m_local[station];
    if (!l.known || !m_host.contains(station))
    {
        l.known = current;
        return std::nullopt;
    }
    const float delta = current - *l.known;
    if (std::fabs(delta) < k_step)
    {
        return std::nullopt;
    }
    l.known = current;
    l.changed_at = now;
    return delta;
}

std::optional<RegisterWear> RegisterWearSync::due(NetId station, const RegisterWear& local, double now,
                                                  double hold) const
{
    auto host = m_host.find(station);
    if (host == m_host.end() || same_wear(host->second, local))
    {
        return std::nullopt;
    }
    if (auto it = m_local.find(station);
        it != m_local.end() && it->second.changed_at && now - *it->second.changed_at < hold)
    {
        return std::nullopt;
    }
    return host->second;
}

void RegisterWearSync::applied(NetId station, float current)
{
    m_local[station].known = current;
}

} // namespace gsscoop::core
