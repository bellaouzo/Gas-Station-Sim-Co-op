#include "Ini.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include <fstream>
#include <initializer_list>
#include <string_view>
#include <system_error>
#include <vector>
#include <Windows.h>

namespace gsscoop::platform
{

void ensure_ini(const std::filesystem::path& path, std::string_view default_text)
{
    std::error_code ec;
    if (std::filesystem::exists(path, ec))
    {
        return;
    }
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream(path) << default_text;
}

std::string ini_string(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key,
                       const std::string& fallback)
{
    wchar_t buf[1024]{};
    const std::wstring wfallback(fallback.begin(), fallback.end());
    GetPrivateProfileStringW(section, key, wfallback.c_str(), buf, static_cast<DWORD>(std::size(buf)),
                             path.wstring().c_str());
    const int len = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
    std::string out(len > 0 ? len - 1 : 0, '\0');
    if (len > 1)
    {
        WideCharToMultiByte(CP_UTF8, 0, buf, -1, out.data(), len, nullptr, nullptr);
    }
    return out;
}

bool ini_write(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key, const std::string& value)
{
    const int len = MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, nullptr, 0);
    std::wstring wide(len > 0 ? len - 1 : 0, L'\0');
    if (len > 1)
    {
        MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, wide.data(), len);
    }
    return WritePrivateProfileStringW(section, key, wide.c_str(), path.wstring().c_str()) != 0;
}

int ini_int(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key, int fallback)
{
    return static_cast<int>(GetPrivateProfileIntW(section, key, fallback, path.wstring().c_str()));
}

bool ini_has_section(const std::filesystem::path& path, const wchar_t* section)
{
    // A double-null-terminated list; the call truncates rather than fails when it is too small.
    std::vector<wchar_t> names(4096);
    const DWORD len =
        GetPrivateProfileSectionNamesW(names.data(), static_cast<DWORD>(names.size()), path.wstring().c_str());
    for (DWORD i = 0; i < len;)
    {
        const std::wstring_view name(names.data() + i);
        if (_wcsicmp(name.data(), section) == 0)
        {
            return true;
        }
        i += static_cast<DWORD>(name.size()) + 1;
    }
    return false;
}

bool same_text(std::string_view a, std::string_view b)
{
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [&](char x, char y) { return lower(x) == lower(y); });
}

std::optional<bool> parse_switch(std::string_view text)
{
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
    {
        text.remove_prefix(1);
    }
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t'))
    {
        text.remove_suffix(1);
    }
    for (const char* on : {"on", "yes", "true", "1"})
    {
        if (same_text(text, on))
        {
            return true;
        }
    }
    for (const char* off : {"off", "no", "false", "0"})
    {
        if (same_text(text, off))
        {
            return false;
        }
    }
    return std::nullopt;
}

} // namespace gsscoop::platform
