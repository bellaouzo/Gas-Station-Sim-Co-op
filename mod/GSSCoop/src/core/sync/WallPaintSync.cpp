#include "WallPaintSync.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

constexpr float k_durability_step = 0.5f;
constexpr float k_colour_step = 0.002f;

bool same_colour(const WallPaint& a, const WallPaint& b)
{
    return std::abs(a.r - b.r) < k_colour_step && std::abs(a.g - b.g) < k_colour_step &&
           std::abs(a.b - b.b) < k_colour_step && std::abs(a.a - b.a) < k_colour_step;
}

bool same_look(const WallPaint& a, const WallPaint& b)
{
    return a.type == b.type && a.wallpaper == b.wallpaper && same_colour(a, b);
}

} // namespace

bool same_paint(const WallPaint& a, const WallPaint& b)
{
    return same_look(a, b) && std::abs(a.current - b.current) < k_durability_step &&
           std::abs(a.max - b.max) < k_durability_step;
}

bool repainted(const WallPaint& before, const WallPaint& after)
{
    return !same_look(before, after) || after.current >= before.current + k_durability_step ||
           after.max >= before.max + k_durability_step;
}

void WallPaintSync::clear()
{
    m_sent.clear();
    m_host.clear();
    m_seen.clear();
    m_reported_at.clear();
}

std::vector<std::pair<WallSideKey, WallPaint>> WallPaintSync::changed(const WallSides& sides)
{
    std::vector<std::pair<WallSideKey, WallPaint>> out;
    for (const auto& [key, paint] : sides)
    {
        auto it = m_sent.find(key);
        if (it == m_sent.end() || !same_paint(it->second, paint))
        {
            m_sent[key] = paint;
            out.emplace_back(key, paint);
        }
    }
    return out;
}

void WallPaintSync::on_host(WallSideKey key, const WallPaint& paint, double now)
{
    Remote& r = m_host[key];
    r.paint = paint;
    r.quiet_from = now;
    r.differs_from.reset();
}

std::optional<WallPaint> WallPaintSync::host_paint(WallSideKey key) const
{
    auto it = m_host.find(key);
    return it == m_host.end() ? std::nullopt : std::optional<WallPaint>(it->second.paint);
}

bool WallPaintSync::settled(WallSideKey key, double now, double grace) const
{
    auto it = m_reported_at.find(key);
    return it == m_reported_at.end() || now - it->second >= grace;
}

std::vector<std::pair<WallSideKey, WallPaint>> WallPaintSync::painted(const WallSides& local, double now)
{
    std::vector<std::pair<WallSideKey, WallPaint>> out;
    for (const auto& [key, paint] : local)
    {
        auto seen = m_seen.find(key);
        if (seen == m_seen.end())
        {
            m_seen.emplace(key, paint);
            continue;
        }
        if (repainted(seen->second, paint))
        {
            out.emplace_back(key, paint);
            m_reported_at[key] = now;
            if (auto it = m_host.find(key); it != m_host.end())
            {
                it->second.quiet_from = now;
                it->second.differs_from.reset();
            }
        }
        seen->second = paint;
    }
    return out;
}

std::optional<WallPaint> WallPaintSync::drift(WallSideKey key, const WallPaint& local, double now, double grace)
{
    auto it = m_host.find(key);
    if (it == m_host.end())
    {
        return std::nullopt;
    }
    Remote& r = it->second;
    if (same_paint(r.paint, local))
    {
        r.differs_from.reset();
        return std::nullopt;
    }
    if (!r.differs_from)
    {
        r.differs_from = now;
    }
    if (now - std::max(*r.differs_from, r.quiet_from) < grace || !settled(key, now, grace))
    {
        return std::nullopt;
    }
    r.differs_from = now;
    return r.paint;
}

} // namespace gsscoop::core
