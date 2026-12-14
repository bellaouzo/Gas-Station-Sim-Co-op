#include "PlayerFiles.h"

#include "WorldSave.h"

#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

namespace gsscoop::platform
{
namespace fs = std::filesystem;

namespace
{

fs::path records_dir(const fs::path& save_dir)
{
    return save_dir / "GSSCoop" / "players";
}

} // namespace

std::string slot_stem(std::string_view slot)
{
    const auto slash = slot.find_last_of("/\\");
    if (slash != std::string_view::npos)
    {
        slot.remove_prefix(slash + 1);
    }
    if (slot.ends_with(".sav"))
    {
        slot.remove_suffix(4);
    }
    return std::string(slot);
}

fs::path player_file(const fs::path& save_dir, std::string_view slot)
{
    return records_dir(save_dir) / (slot_stem(slot) + ".txt");
}

std::optional<std::string> newest_world_slot(const fs::path& save_dir)
{
    const auto newest = pick_host_save(save_dir, fs::file_time_type::min(), "");
    if (!newest)
    {
        return std::nullopt;
    }
    return newest->stem().string();
}

bool write_player_file(const fs::path& save_dir, std::string_view slot, std::string_view text, std::string& error)
{
    if (slot_stem(slot).empty())
    {
        error = "no save slot";
        return false;
    }
    std::error_code ec;
    fs::create_directories(records_dir(save_dir), ec);
    const fs::path path = player_file(save_dir, slot);
    fs::path temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!out)
        {
            error = "could not write " + temp.string();
            return false;
        }
    }
    fs::rename(temp, path, ec);
    if (ec)
    {
        error = "could not replace " + path.string() + ": " + ec.message();
        fs::remove(temp, ec);
        return false;
    }
    return true;
}

std::optional<std::string> read_player_file(const fs::path& save_dir, std::string_view slot)
{
    if (slot_stem(slot).empty())
    {
        return std::nullopt;
    }
    std::ifstream in(player_file(save_dir, slot), std::ios::binary);
    if (!in)
    {
        return std::nullopt;
    }
    return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

int prune_player_files(const fs::path& save_dir)
{
    std::vector<fs::path> stale;
    std::error_code ec;
    fs::directory_iterator it(records_dir(save_dir), ec);
    for (; !ec && it != fs::directory_iterator(); it.increment(ec))
    {
        const fs::path& path = it->path();
        std::error_code e;
        fs::path save = save_dir / path.stem();
        save += ".sav";
        if (it->is_regular_file(e) && path.extension() == ".txt" && !fs::exists(save, e) && !e)
        {
            stale.push_back(path);
        }
    }
    int removed = 0;
    for (const auto& path : stale)
    {
        removed += fs::remove(path, ec) ? 1 : 0;
    }
    return removed;
}

} // namespace gsscoop::platform
