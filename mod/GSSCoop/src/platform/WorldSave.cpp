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
    return files.front().path;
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

WorldWrite write_over_world_saves(const fs::path& dir, std::span<const std::uint8_t> data, std::string_view host_file)
{
    const std::string suffix = lower(level_suffix(host_file));
    WorldWrite result;
    for (const auto& f : world_files(dir))
    {
        if (lower(level_suffix(f.path.filename().string())) != suffix)
        {
            continue;
        }
        std::ofstream out(f.path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        out.close();
        if (!out)
        {
            result.error = std::format("could not write {}", f.path.string());
            return result;
        }
        ++result.files;
    }
    if (result.files == 0)
    {
        result.error = std::format("you have no save for this level (*_{}.sav)", level_suffix(host_file));
    }
    return result;
}

} // namespace gsscoop::platform
