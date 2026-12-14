#include "WorldSave.h"

#include "SaveGuard.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <fstream>
#include <system_error>

namespace gsscoop::platform
{
namespace
{

namespace fs = std::filesystem;

struct WorldFile
{
    fs::path path;
    fs::file_time_type written;
};

// newest first
std::vector<WorldFile> world_files(const fs::path& dir)
{
    std::vector<WorldFile> out;
    std::error_code ec;
    fs::directory_iterator it(dir, ec);
    for (; !ec && it != fs::directory_iterator(); it.increment(ec))
    {
        std::error_code e;
        if (it->is_regular_file(e) && is_world_file(it->path().filename().string()))
        {
            const auto written = fs::last_write_time(it->path(), e);
            if (!e)
            {
                out.push_back({it->path(), written});
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const WorldFile& a, const WorldFile& b) { return a.written > b.written; });
    return out;
}

std::string lower(std::string_view text)
{
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

} // namespace

bool is_world_file(std::string_view name)
{
    return is_world_save(name) && name != "SaveSlots.sav";
}

std::string level_suffix(std::string_view name)
{
    if (name.ends_with(".sav"))
    {
        name.remove_suffix(4);
    }
    const auto underscore = name.rfind('_');
    return underscore == std::string_view::npos ? std::string() : std::string(name.substr(underscore + 1));
}

std::vector<fs::path> world_files_by_time(const fs::path& dir)
{
    std::vector<fs::path> out;
    for (auto& f : world_files(dir))
    {
        out.push_back(std::move(f.path));
    }
    return out;
}

bool has_loadable_save(const fs::path& dir)
{
    std::error_code ec;
    return fs::exists(dir / "SaveSlots.sav", ec) && !world_files(dir).empty();
}

std::optional<fs::path> pick_host_save(const fs::path& dir, fs::file_time_type loaded_at, std::string_view loaded_slot)
{
    const auto files = world_files(dir);
    if (files.empty())
    {
        return std::nullopt;
    }
    if (files.front().written >= loaded_at)
    {
        return files.front().path;
    }
    // the game may name the slot bare, with .sav or with a folder
    const auto slash = loaded_slot.find_last_of("/\\");
    if (slash != std::string_view::npos)
    {
        loaded_slot.remove_prefix(slash + 1);
    }
    if (loaded_slot.ends_with(".sav"))
    {
        loaded_slot.remove_suffix(4);
    }
    const std::string slot = lower(loaded_slot);
    for (const auto& f : files)
    {
        if (!slot.empty() && lower(f.path.stem().string()) == slot)
        {
            return f.path;
        }
    }
    return std::nullopt;
}

std::vector<std::uint8_t> read_save(const fs::path& path, std::uintmax_t max_size)
{
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || size == 0 || size > max_size)
    {
        return {};
    }
    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    std::ifstream in(path, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())))
    {
        return {};
    }
    return data;
}

std::string join_slot_name(std::string_view host_file)
{
    const bool plain =
        !host_file.empty() && host_file.size() <= 64 && std::all_of(host_file.begin(), host_file.end(), [](char c) {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.';
        });
    if (plain && is_world_file(host_file) && host_file.find("..") == std::string_view::npos)
    {
        return std::string(host_file.substr(0, host_file.size() - 4));
    }
    std::string suffix = plain ? level_suffix(host_file) : std::string();
    return "AutoSave1_" + (suffix.empty() ? std::string("DM") : suffix);
}

WorldWrite write_host_save(const fs::path& dir, std::span<const std::uint8_t> data, std::string_view host_file)
{
    WorldWrite result;
    result.slot = join_slot_name(host_file);
    const std::string suffix = lower(level_suffix(result.slot));
    const fs::path own = dir / (result.slot + ".sav");
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::vector<fs::path> targets{own};
    for (const auto& f : world_files(dir))
    {
        if (lower(level_suffix(f.path.filename().string())) == suffix && !fs::equivalent(f.path, own, ec))
        {
            targets.push_back(f.path);
        }
    }
    for (const auto& path : targets)
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        out.close();
        if (!out)
        {
            result.error = std::format("could not write {}", path.string());
            return result;
        }
        ++result.files;
    }
    return result;
}

} // namespace gsscoop::platform
