#pragma once
// Thin wrappers over the Win32 profile API. None of these throw.
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace gsscoop::platform
{

// Only writes if the file doesn't exist yet.
void ensure_ini(const std::filesystem::path& path, std::string_view default_text);

std::string ini_string(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key,
                       const std::string& fallback);

// replaces just that key and keeps the rest of the file, comments included
bool ini_write(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key, const std::string& value);

int ini_int(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key, int fallback);

// The file has a [section] line, even with nothing under it.
bool ini_has_section(const std::filesystem::path& path, const wchar_t* section);

// on/off, yes/no, true/false or 1/0, any case; nothing for anything else
std::optional<bool> parse_switch(std::string_view text);

// ASCII case-insensitive
bool same_text(std::string_view a, std::string_view b);

} // namespace gsscoop::platform
