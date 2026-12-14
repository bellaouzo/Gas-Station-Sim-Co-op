#include "UpdatePlan.h"

#include "ReleaseList.h"

#include <algorithm>
#include <cctype>

namespace gsscoop::core
{
namespace
{

std::string lower(std::string_view s)
{
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

// What follows "ue4ss/mods/gsscoop/" at the start of the name or after a '/'.
std::optional<std::string_view> after_marker(std::string_view name, std::string_view marker)
{
    const std::string low = lower(name);
    for (std::size_t at = low.find(marker); at != std::string::npos; at = low.find(marker, at + 1))
    {
        if (at == 0 || low[at - 1] == '/')
        {
            return name.substr(at + marker.size());
        }
    }
    return std::nullopt;
}

bool safe_part(std::string_view part)
{
    if (part.empty() || part == "." || part == ".." || part[0] == '.' || part.back() == ' ' || part.back() == '.')
    {
        return false;
    }
    return std::all_of(part.begin(), part.end(),
                       [](unsigned char c) { return std::isalnum(c) || c == '.' || c == '_' || c == '-' || c == ' '; });
}

std::vector<std::string_view> parts_of(std::string_view path)
{
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (start <= path.size())
    {
        const std::size_t slash = path.find('/', start);
        parts.push_back(path.substr(start, slash == std::string_view::npos ? std::string_view::npos : slash - start));
        if (slash == std::string_view::npos)
        {
            break;
        }
        start = slash + 1;
    }
    return parts;
}

} // namespace

std::optional<std::string> mod_file_path(std::string_view zip_name)
{
    if (zip_name.find('\\') != std::string_view::npos || zip_name.find(':') != std::string_view::npos)
    {
        return std::nullopt;
    }
    const auto rest = after_marker(zip_name, "ue4ss/mods/gsscoop/");
    if (!rest || rest->empty() || rest->back() == '/')
    {
        return std::nullopt;
    }
    const auto parts = parts_of(*rest);
    if (!std::all_of(parts.begin(), parts.end(), safe_part))
    {
        return std::nullopt;
    }
    const std::string top = lower(parts.front());
    const std::string file = lower(parts.back());
    if (file.ends_with(".ini") || file.ends_with(".log"))
    {
        return std::nullopt;
    }
    if (parts.size() > 1 && top != "dlls" && top != "ui")
    {
        return std::nullopt; // config, logs and anything new stay the player's
    }
    return std::string(*rest);
}

bool is_ue4ss_dll(std::string_view zip_name)
{
    const std::string low = lower(zip_name);
    return low == "ue4ss/ue4ss.dll" || low.ends_with("/ue4ss/ue4ss.dll");
}

UpdatePlan plan_update(const std::vector<ZipEntry>& entries)
{
    UpdatePlan plan;
    std::uint64_t total = 0;
    bool has_dll = false;
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        const ZipEntry& e = entries[i];
        if (e.is_folder())
        {
            continue;
        }
        if (is_ue4ss_dll(e.name))
        {
            plan.ue4ss_dll = i;
            continue;
        }
        auto path = mod_file_path(e.name);
        if (!path)
        {
            continue;
        }
        const bool duplicate = std::any_of(plan.files.begin(), plan.files.end(),
                                           [&](const auto& f) { return lower(f.second) == lower(*path); });
        if (duplicate)
        {
            plan.problem = "the zip lists " + *path + " twice";
            return plan;
        }
        has_dll = has_dll || lower(*path) == "dlls/main.dll";
        total += e.size;
        plan.files.emplace_back(i, std::move(*path));
    }
    if (!has_dll)
    {
        plan.problem = "the zip has no GSSCoop dlls/main.dll";
    }
    else if (total > k_max_update_bytes)
    {
        plan.problem = "the zip's GSSCoop files are too large";
    }
    return plan;
}

std::optional<ReleaseMarker> parse_release_marker(std::string_view text)
{
    ReleaseMarker marker;
    std::size_t start = 0;
    while (start < text.size())
    {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos)
        {
            end = text.size();
        }
        std::string_view line = text.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
        {
            line.remove_suffix(1);
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos)
        {
            continue;
        }
        const std::string_view key = line.substr(0, eq);
        const std::string_view value = line.substr(eq + 1);
        if (key == "version")
        {
            marker.version = std::string(value);
        }
        else if (lower(key) == "main.dll")
        {
            marker.dll_sha256 = sha256_from_digest(value);
        }
    }
    if (marker.version.empty() || marker.dll_sha256.empty())
    {
        return std::nullopt;
    }
    return marker;
}

bool is_release_install(const std::optional<ReleaseMarker>& marker, std::string_view version,
                        std::string_view dll_sha256)
{
    return marker && !dll_sha256.empty() && marker->version == version && marker->dll_sha256 == lower(dll_sha256);
}

} // namespace gsscoop::core
