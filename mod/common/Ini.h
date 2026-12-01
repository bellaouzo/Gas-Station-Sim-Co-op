#pragma once
// Tiny INI helpers shared by every mod (Win32 profile API underneath). Never throw.
#include <filesystem>
#include <string>
#include <string_view>

namespace gsscoop::platform
{

// Writes default_text to path if the file does not exist yet (creating parent directories).
void ensure_ini(const std::filesystem::path& path, std::string_view default_text);

std::string ini_string(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key,
                       const std::string& fallback);

int ini_int(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key, int fallback);

} // namespace gsscoop::platform
