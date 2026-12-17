#include "RegisterWearSync.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string>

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

bool dirt_param(std::string_view name)
{
    std::string lower(name);
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    constexpr std::array<std::string_view, 6> k_motion{"speed", "pan", "offset", "time", "distance", "scroll"};
    return std::none_of(k_motion.begin(), k_motion.end(),
                        [&](std::string_view word) { return lower.find(word) != std::string::npos; });
}

MaterialLook dirt_only(MaterialLook look)
{
    std::erase_if(look.colors, [](const PaintColor& c) { return !dirt_param(c.name); });
    std::erase_if(look.scalars, [](const PaintScalar& s) { return !dirt_param(s.name); });
    return look;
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
    if (holding(station, now, hold))
    {
        return std::nullopt;
    }
    return host->second;
}

bool RegisterWearSync::holding(NetId station, double now, double hold) const
{
    const auto it = m_local.find(station);
    return it != m_local.end() && it->second.changed_at && now - *it->second.changed_at < hold;
}

void RegisterWearSync::applied(NetId station, float current)
{
    m_local[station].known = current;
}

} // namespace gsscoop::core
