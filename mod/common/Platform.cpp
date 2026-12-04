#include "Platform.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
// clang-format off
#include <Windows.h>
#include <shellapi.h>
// clang-format on

#include <cstdlib>
#include <cstring>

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

bool key_held(int virtual_key)
{
    return (GetAsyncKeyState(virtual_key) & 0x8000) != 0;
}

std::wstring utf8_to_wide(std::string_view text)
{
    if (text.empty())
    {
        return {};
    }
    const int size = static_cast<int>(text.size());
    const int count = MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(count), wchar_t{});
    MultiByteToWideChar(CP_UTF8, 0, text.data(), size, wide.data(), count);
    return wide;
}

std::string wide_to_utf8(std::wstring_view text)
{
    if (text.empty())
    {
        return {};
    }
    const int size = static_cast<int>(text.size());
    const int count = WideCharToMultiByte(CP_UTF8, 0, text.data(), size, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(count), char{});
    WideCharToMultiByte(CP_UTF8, 0, text.data(), size, out.data(), count, nullptr, nullptr);
    return out;
}

bool copy_to_clipboard(std::string_view text)
{
    const std::wstring wide = utf8_to_wide(text);
    const std::size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory)
    {
        return false;
    }
    if (void* dest = GlobalLock(memory))
    {
        std::memcpy(dest, wide.c_str(), bytes);
        GlobalUnlock(memory);
    }
    if (!OpenClipboard(nullptr))
    {
        GlobalFree(memory);
        return false;
    }
    EmptyClipboard();
    const bool ok = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
    CloseClipboard();
    if (!ok)
    {
        GlobalFree(memory); // on success the clipboard owns it
    }
    return ok;
}

std::string env_var(const char* name)
{
    char* value = nullptr;
    std::size_t size = 0;
    std::string text;
    if (_dupenv_s(&value, &size, name) == 0 && value)
    {
        text = value;
        std::free(value);
    }
    return text;
}

} // namespace gsscoop::platform
