#include "TraceFilter.h"

#include <algorithm>

namespace gsstracer
{

std::vector<std::string> split_list(std::string_view text, char separator)
{
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= text.size())
    {
        const std::size_t end = std::min(text.find(separator, start), text.size());
        std::string_view item = text.substr(start, end - start);
        while (!item.empty() && (item.front() == ' ' || item.front() == '\t'))
        {
            item.remove_prefix(1);
        }
        while (!item.empty() && (item.back() == ' ' || item.back() == '\t'))
        {
            item.remove_suffix(1);
        }
        if (!item.empty())
        {
            out.emplace_back(item);
        }
        start = end + 1;
    }
    return out;
}

bool contains_any(std::string_view path, const std::vector<std::string>& substrings)
{
    return std::any_of(substrings.begin(), substrings.end(),
                       [&](const std::string& s) { return path.find(s) != std::string_view::npos; });
}

bool TraceFilter::matches(std::string_view path) const
{
    const auto& inc = m_settings.include_prefixes;
    const bool included =
        inc.empty() || std::any_of(inc.begin(), inc.end(), [&](const std::string& p) { return path.starts_with(p); });
    if (!included)
    {
        return false;
    }
    return !contains_any(path, m_settings.exclude_substrings);
}

TraceFilter::Verdict TraceFilter::on_call(std::uintptr_t key, double now, std::uint64_t frame, bool kept)
{
    if (m_baseline)
    {
        if (!kept)
        {
            m_stats[key].muted = true;
        }
        return Verdict::Skip;
    }
    Stats& s = m_stats[key];
    if (s.muted)
    {
        return Verdict::Skip;
    }

    const bool first_call = s.window_start < 0.0;
    if (first_call || frame != s.last_frame)
    {
        s.streak = (!first_call && frame == s.last_frame + 1) ? s.streak + 1 : 1;
        s.last_frame = frame;
    }
    if (m_settings.per_frame_streak > 0 && s.streak >= m_settings.per_frame_streak)
    {
        s.muted = true;
        return Verdict::BecameHot;
    }

    if (first_call || now - s.window_start >= 1.0)
    {
        s.window_start = now;
        s.count = 0;
    }
    if (++s.count > m_settings.hot_calls_per_second)
    {
        s.muted = true;
        return Verdict::BecameHot;
    }
    return Verdict::Log;
}

void TraceFilter::clear_mutes()
{
    m_stats.clear();
}

std::size_t TraceFilter::muted_count() const
{
    return static_cast<std::size_t>(
        std::count_if(m_stats.begin(), m_stats.end(), [](const auto& kv) { return kv.second.muted; }));
}

} // namespace gsstracer
