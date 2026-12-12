#include "PerfWindow.h"

#include <algorithm>
#include <format>

namespace gsscoop::core
{

void PerfWindow::frame(double now, double gap, double hook_seconds, std::uint64_t checked, std::string_view top_hook,
                       double top_seconds)
{
    if (m_next_report <= 0.0)
    {
        m_next_report = now + k_report_interval;
    }
    ++m_frames;
    m_time += gap;
    m_longest = std::max(m_longest, gap);
    m_long += gap >= k_long_frame ? 1 : 0;
    m_hooks += hook_seconds;
    if (hook_seconds > m_hooks_worst)
    {
        m_hooks_worst = hook_seconds;
        m_worst_hook.assign(top_hook);
        m_worst_hook_time = top_seconds;
    }
    m_checked += checked;
}

std::string PerfWindow::report(double now, std::vector<HookTime> hooks, std::size_t most)
{
    const double frames = static_cast<double>(std::max<std::uint64_t>(m_frames, 1));
    const double fps = m_time > 0.0 ? static_cast<double>(m_frames) / m_time : 0.0;
    const std::string worst_hook = m_worst_hook.empty()
                                       ? std::string{}
                                       : std::format(", {:.1f} of it in {}", m_worst_hook_time * 1000.0, m_worst_hook);
    std::string line = std::format("game: {:.0f} fps average, the longest frame {:.0f} ms, {} of {:.0f} ms or more; "
                                   "hook callbacks {:.2f} ms a frame (the most in one frame {:.1f} ms{}), {:.0f} game "
                                   "calls checked a frame",
                                   fps, m_longest * 1000.0, m_long, k_long_frame * 1000.0, m_hooks * 1000.0 / frames,
                                   m_hooks_worst * 1000.0, worst_hook, static_cast<double>(m_checked) / frames);
    std::sort(hooks.begin(), hooks.end(), [](const HookTime& a, const HookTime& b) { return a.seconds > b.seconds; });
    std::size_t shown = 0;
    for (const HookTime& h : hooks)
    {
        if (shown == most || h.calls == 0)
        {
            break;
        }
        line += std::format("{} {} {:.3f} ms a frame ({:.1f} calls)", shown == 0 ? "; most in" : ",", h.name,
                            h.seconds * 1000.0 / frames, static_cast<double>(h.calls) / frames);
        ++shown;
    }
    reset();
    m_next_report = now + k_report_interval;
    return line;
}

void PerfWindow::reset()
{
    *this = PerfWindow{};
}

} // namespace gsscoop::core
