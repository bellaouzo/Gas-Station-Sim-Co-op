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

} // namespace gsscoop::platform
