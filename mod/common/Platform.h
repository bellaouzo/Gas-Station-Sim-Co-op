#pragma once
// Keep <windows.h> out of this header.
#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>

namespace gsscoop::platform
{

inline double now_seconds()
{
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// UE4SS keybinds fire in every running game instance, so key handlers check this first.
bool own_window_has_focus();

// opens the folder in Explorer; false if the shell refused
bool open_folder(const std::filesystem::path& folder);

// Polls the physical key state (a Windows virtual-key code). Callers still check own_window_has_focus.
bool key_held(int virtual_key);

// Invalid sequences become U+FFFD.
std::wstring utf8_to_wide(std::string_view text);
std::string wide_to_utf8(std::wstring_view text);

// An environment variable of this process; empty when it is not set.
std::string env_var(const char* name);

// Puts text on the Windows clipboard; false if another program holds it open.
bool copy_to_clipboard(std::string_view text);

} // namespace gsscoop::platform
