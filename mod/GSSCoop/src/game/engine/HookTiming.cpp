#include "HookTiming.h"

#include <string>

namespace gsscoop::game
{
namespace
{

using namespace hook_timing;

// Below this a frame's hooks aren't worth naming.
constexpr double k_name_top = 0.001;

std::string hook_name(const HookEntry& entry)
{
    const auto dot = entry.path.rfind('.');
    return entry.system + " " + (dot == std::string::npos ? entry.path : entry.path.substr(dot + 1));
}

} // namespace

HookRegistry::OwnWork::OwnWork()
{
    ++g_own_work;
}

HookRegistry::OwnWork::~OwnWork()
{
    --g_own_work;
}

HookRegistry::FrameTime HookRegistry::take_frame()
{
    FrameTime out{g_frame_seconds, g_checked};
    const HookEntry* top = nullptr;
    for (HookEntry* entry : g_frame_entries)
    {
        if (!top || entry->frame_seconds > top->frame_seconds)
        {
            top = entry;
        }
    }
    if (top && out.seconds >= k_name_top)
    {
        out.top = hook_name(*top);
        out.top_seconds = top->frame_seconds;
    }
    for (HookEntry* entry : g_frame_entries)
    {
        entry->frame_seconds = 0.0;
    }
    g_frame_entries.clear();
    g_frame_seconds = 0.0;
    g_checked = 0;
    return out;
}

std::vector<core::HookTime> HookRegistry::take_window()
{
    std::vector<core::HookTime> out;
    for (auto& entry : m_entries)
    {
        if (entry->calls > 0)
        {
            out.push_back(core::HookTime{hook_name(*entry), entry->calls, entry->seconds});
        }
        entry->calls = 0;
        entry->seconds = 0.0;
    }
    return out;
}

} // namespace gsscoop::game
