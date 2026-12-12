#pragma once
// The game's frame rate and the time spent in the mod's hook callbacks, summed over a report window.
// The mod's own tick is in TickProfile; hooks run inside the game's calls, outside that tick.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

struct HookTime
{
    std::string name;
    std::uint64_t calls{};
    double seconds{};
};

class PerfWindow
{
  public:
    static constexpr double k_report_interval = 30.0;
    static constexpr double k_long_frame = 0.05;

    // One game frame: the time since the last one, the hook callback time in it and how many game calls
    // the hooks checked (Blueprint functions and ProcessEvent calls, hooked or not). top_hook is the hook
    // that took the most of that time, with its share.
    void frame(double now, double gap, double hook_seconds, std::uint64_t checked, std::string_view top_hook = {},
               double top_seconds = 0.0);
    bool due(double now) const { return m_frames > 0 && now >= m_next_report; }
    // The window's line, then a new window starts. hooks: what each hook took in the window.
    std::string report(double now, std::vector<HookTime> hooks, std::size_t most = 3);
    void reset();

  private:
    std::uint64_t m_frames{};
    double m_time{};
    double m_longest{};
    std::uint64_t m_long{};
    double m_hooks{};
    double m_hooks_worst{};
    std::string m_worst_hook;
    double m_worst_hook_time{};
    std::uint64_t m_checked{};
    double m_next_report{};
};

} // namespace gsscoop::core
