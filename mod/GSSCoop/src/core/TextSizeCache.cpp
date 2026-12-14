#include "TextSizeCache.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

constexpr float k_same = 0.5f;

} // namespace

bool TextSizeCache::begin_frame(float ui, int view_w, int view_h, double now)
{
    if (ui != m_ui || view_w != m_view_w || view_h != m_view_h)
    {
        m_ui = ui;
        m_view_w = view_w;
        m_view_h = view_h;
        m_before.clear();
        drop(now, true);
        return true;
    }
    if (m_sizes.size() > k_max_entries)
    {
        m_before.clear();
        drop(now, false);
        return true;
    }
    if (now >= m_next_refresh)
    {
        m_before = std::move(m_sizes);
        drop(now, false);
        return true;
    }
    return false;
}

void TextSizeCache::drop(double now, bool restart)
{
    m_sizes.clear();
    if (restart)
    {
        m_refresh_gap = k_first_refresh;
    }
    m_next_refresh = now + m_refresh_gap;
    m_refresh_gap = std::min(m_refresh_gap * 2, k_max_refresh);
}

std::optional<TextSize> TextSizeCache::find(std::string_view text, float px) const
{
    const auto it = m_sizes.find(std::make_pair(std::string(text), px));
    return it != m_sizes.end() ? std::optional(it->second) : std::nullopt;
}

std::optional<TextSize> TextSizeCache::store(std::string_view text, float px, TextSize size)
{
    if (!text.empty() && (size.w <= 0.f || size.h <= 0.f))
    {
        return std::nullopt;
    }
    Key key{std::string(text), px};
    std::optional<TextSize> changed;
    if (const auto it = m_before.find(key); it != m_before.end())
    {
        const TextSize old = it->second;
        if (std::abs(old.w - size.w) > k_same || std::abs(old.h - size.h) > k_same)
        {
            changed = old;
        }
    }
    m_sizes.insert_or_assign(std::move(key), size);
    return changed;
}

} // namespace gsscoop::core
