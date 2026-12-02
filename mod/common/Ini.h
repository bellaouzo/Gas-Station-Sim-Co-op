#pragma once
// Thin wrappers over the Win32 profile API. None of these throw.
#include <filesystem>
#include <string>
#include <string_view>

namespace gsscoop::platform
{

// Only writes if the file doesn't exist yet.
void ensure_ini(const std::filesystem::path& path, std::string_view default_text);

std::string ini_string(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key,
                       const std::string& fallback);

// replaces just that key and keeps the rest of the file, comments included
bool ini_write(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key,
               const std::string& value);

int ini_int(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key, int fallback);

} // namespace gsscoop::platform
