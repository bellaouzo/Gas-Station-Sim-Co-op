#pragma once
// Keep <windows.h> out of this header.
#include <chrono>

namespace gsscoop::platform
{

inline double now_seconds()
{
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// UE4SS keybinds fire in every running game instance, so key handlers check this first.
bool own_window_has_focus();

} // namespace gsscoop::platform
