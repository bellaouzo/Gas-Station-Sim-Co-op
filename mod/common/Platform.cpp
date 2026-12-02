#include "Platform.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

namespace gsscoop::platform
{

bool own_window_has_focus()
{
    const HWND foreground = GetForegroundWindow();
    if (!foreground)
    {
        return false;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(foreground, &pid);
    return pid == GetCurrentProcessId();
}

bool open_folder(const std::filesystem::path& folder)
{
    const auto result = ShellExecuteW(nullptr, L"open", folder.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result) > 32;
}

} // namespace gsscoop::platform
