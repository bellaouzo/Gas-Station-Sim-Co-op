#include "WallPaintSync.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

constexpr float k_durability_step = 0.5f;
constexpr float k_colour_step = 0.002f;
// A fresh coat over worn paint: more durability than this share of the maximum.
constexpr float k_fresh_coat = 0.05f;

bool same_colour(const WallPaint& a, const WallPaint& b)
{
    return std::abs(a.r - b.r) < k_colour_step && std::abs(a.g - b.g) < k_colour_step &&
           std::abs(a.b - b.b) < k_colour_step && std::abs(a.a - b.a) < k_colour_step;
}

bool full(const WallPaint& p)
{
    return p.max > 0.f && p.current >= p.max - k_durability_step;
}

} // namespace

bool same_look(const WallPaint& a, const WallPaint& b)
{
    return a.type == b.type && a.wallpaper == b.wallpaper && same_colour(a, b);
}

bool repainted(const WallPaint& before, const WallPaint& after)
{
    return !same_look(before, after) || after.current >= before.current + k_durability_step ||
           after.max >= before.max + k_durability_step;
}

bool worth_applying(const WallPaint& local, const WallPaint& remote)
{
    return !same_look(local, remote) || remote.current > local.current + k_fresh_coat * std::max(remote.max, 1.f);
}

void WallPaintSync::clear()
{
    m_seen.clear();
    m_host.clear();
}

std::vector<std::pair<WallSideKey, WallPaint>> WallPaintSync::finished(const WallSides& local, double now,
                                                                       const std::set<NetId>& painting)
{
    std::vector<std::pair<WallSideKey, WallPaint>> out;
    for (const auto& [key, paint] : local)
    {
        auto it = m_seen.find(key);
        if (it == m_seen.end())
        {
            m_seen.emplace(key, Seen{paint, std::nullopt});
            continue;
        }
        Seen& s = it->second;
        if (repainted(s.paint, paint))
        {
            s.changed_at = now;
        }
        s.paint = paint;
        if (!s.changed_at)
        {
            continue;
        }
        const bool open = painting.contains(key.wall);
        if (full(paint) || (!open && now - *s.changed_at >= k_settle))
        {
            out.emplace_back(key, paint);
            s.changed_at.reset();
        }
    }
    return out;
}

bool WallPaintSync::pending(WallSideKey key) const
{
    auto it = m_seen.find(key);
    return it != m_seen.end() && it->second.changed_at.has_value();
}

void WallPaintSync::seen(WallSideKey key, const WallPaint& paint)
{
    m_seen[key] = Seen{paint, std::nullopt};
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

std::optional<WallPaint> WallPaintSync::drift(WallSideKey key, const WallPaint& local, double now, double grace,
                                              bool painting)
{
    auto it = m_host.find(key);
    if (it == m_host.end())
    {
        return std::nullopt;
    }
    Remote& r = it->second;
    if (same_look(r.paint, local) || painting || pending(key))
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
    return r.paint;
}

} // namespace gsscoop::core
