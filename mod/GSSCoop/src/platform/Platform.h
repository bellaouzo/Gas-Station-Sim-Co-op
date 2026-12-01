#pragma once
// Small OS helpers. No UE4SS includes; no <windows.h> leakage into users of this header.
#include <chrono>

namespace gsscoop::platform
{

// Monotonic seconds; used for send pacing and interpolation.
inline double now_seconds()
{
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// True only if the foreground window belongs to THIS process. UE4SS keybinds fire for any focused
// Unreal window, so with two game instances open both would react without this check.
bool own_window_has_focus();

} // namespace gsscoop::platform
