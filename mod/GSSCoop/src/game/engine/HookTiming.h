#pragma once
// What HookRegistry's callbacks cost: per hook, and per frame outside the mod's own work. Game thread only.
#include "HookRegistry.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <vector>

namespace gsscoop::game::hook_timing
{

inline int g_own_work = 0;
inline int g_timed_depth = 0; // a callback can call a hooked function itself; only the outer one adds to the frame
inline double g_frame_seconds = 0.0;
inline std::uint64_t g_checked = 0;
inline std::vector<HookEntry*> g_frame_entries; // the entries with frame_seconds this frame

// Times one callback into its hook's totals and, outside the mod's own work, into the frame's.
class Timed
{
  public:
    explicit Timed(HookEntry& entry) : m_entry(entry), m_start(std::chrono::steady_clock::now()) { ++g_timed_depth; }
    ~Timed()
    {
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count();
        --g_timed_depth;
        ++m_entry.calls;
        m_entry.seconds += seconds;
        if (g_timed_depth == 0 && g_own_work == 0)
        {
            g_frame_seconds += seconds;
            if (m_entry.frame_seconds == 0.0)
            {
                g_frame_entries.push_back(&m_entry);
            }
            m_entry.frame_seconds += std::max(seconds, 1e-9); // nonzero, so it is listed once
        }
    }
    Timed(const Timed&) = delete;
    Timed& operator=(const Timed&) = delete;

  private:
    HookEntry& m_entry;
    std::chrono::steady_clock::time_point m_start;
};

} // namespace gsscoop::game::hook_timing
