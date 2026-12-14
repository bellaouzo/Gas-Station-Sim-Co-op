#include "WorldFolders.h"

#include "PlayerFiles.h"
#include "WorldSave.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <format>
#include <fstream>
#include <iterator>
#include <system_error>

namespace gsscoop::platform
{
namespace
{

namespace fs = std::filesystem;

constexpr int k_first_slot_number = 9001;

// Letters, digits and dashes only, so it can never name a folder outside the root.
bool safe_id(std::string_view id)
{
    return !id.empty() && id.size() <= 40 && id.front() != '-' && std::all_of(id.begin(), id.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '-';
    });
}

fs::path tmp_beside(const fs::path& path)
{
    fs::path tmp = path;
    tmp += ".tmp";
    return tmp;
}

fs::path active_marker(const fs::path& root)
{
    return root / "active.txt";
}

} // namespace

fs::path worlds_root(const fs::path& save_dir)
{
    return save_dir.parent_path() / "GSSCoop" / "worlds";
}

std::vector<WorldFolder> list_worlds(const fs::path& root)
{
    std::vector<WorldFolder> out;
    std::error_code ec;
    fs::directory_iterator it(root, ec);
    for (; !ec && it != fs::directory_iterator(); it.increment(ec))
    {
        std::error_code e;
        const std::string id = it->path().filename().string();
        if (!it->is_directory(e) || !safe_id(id))
        {
            continue;
        }
        if (auto world = find_world(root, id))
        {
            out.push_back(std::move(*world));
        }
    }
    return out;
}

std::optional<WorldFolder> find_world(const fs::path& root, std::string_view id)
{
    if (!safe_id(id))
    {
        return std::nullopt;
    }
    WorldFolder world{std::string(id), root / std::string(id), {}, false};
    auto text = read_file(world.meta());
    if (!text)
    {
        return std::nullopt;
    }
    world.meta_text = std::move(*text);
    std::error_code ec;
    world.has_save = fs::is_regular_file(world.save(), ec) && fs::file_size(world.save(), ec) > 0;
    return world;
}

bool write_file(const fs::path& path, std::string_view text, std::string& error)
{
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    const fs::path tmp = tmp_beside(path);
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!out)
        {
            error = "could not write " + tmp.string();
            return false;
        }
    }
    fs::rename(tmp, path, ec);
    if (ec)
    {
        error = std::format("could not replace {}: {}", path.string(), ec.message());
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

std::optional<std::string> read_file(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
    {
        return std::nullopt;
    }
    return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool copy_whole(const fs::path& from, const fs::path& to, std::string& error)
{
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    const fs::path tmp = tmp_beside(to);
    fs::copy_file(from, tmp, fs::copy_options::overwrite_existing, ec);
    if (ec)
    {
        error = std::format("could not copy {}: {}", from.string(), ec.message());
        return false;
    }
    if (const auto time = fs::last_write_time(from, ec); !ec)
    {
        fs::last_write_time(tmp, time, ec);
    }
    fs::rename(tmp, to, ec);
    if (ec)
    {
        error = std::format("could not replace {}: {}", to.string(), ec.message());
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

std::optional<WorldFolder> create_world(const fs::path& root, const std::string& id, std::string_view meta_text,
                                        std::string& error)
{
    std::error_code ec;
    if (!safe_id(id) || fs::exists(root / id, ec))
    {
        error = "no free folder for the world " + id;
        return std::nullopt;
    }
    WorldFolder world{id, root / id, std::string(meta_text), false};
    fs::create_directories(world.dir, ec);
    if (ec)
    {
        error = std::format("could not create {}: {}", world.dir.string(), ec.message());
        return std::nullopt;
    }
    if (!write_file(world.meta(), meta_text, error))
    {
        fs::remove_all(world.dir, ec);
        return std::nullopt;
    }
    return world;
}

bool delete_world(const fs::path& root, std::string_view id, std::string& error)
{
    std::error_code ec;
    const fs::path dir = root / std::string(id);
    if (!safe_id(id) || !fs::is_directory(dir, ec))
    {
        error = "no co-op world " + std::string(id);
        return false;
    }
    fs::remove_all(dir, ec);
    if (ec)
    {
        error = std::format("could not remove {}: {}", dir.string(), ec.message());
        return false;
    }
    return true;
}

std::vector<SaveChoice> importable_saves(const fs::path& save_dir, const std::vector<SlotRow>& rows)
{
    std::vector<SaveChoice> out;
    std::error_code ec;
    const auto add = [&](SaveChoice choice) {
        const bool seen =
            std::any_of(out.begin(), out.end(), [&](const SaveChoice& c) { return c.slot == choice.slot; });
        if (choice.slot.empty() || seen || !fs::is_regular_file(save_dir / (choice.slot + ".sav"), ec))
        {
            return;
        }
        choice.has_records = fs::is_regular_file(player_file(save_dir, choice.slot), ec);
        out.push_back(std::move(choice));
    };
    for (const auto& row : rows)
    {
        add(SaveChoice{row.name, row.days, row.level, row.real_time, false});
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const SaveChoice& a, const SaveChoice& b) { return a.real_time > b.real_time; });
    if (rows.empty())
    {
        for (const auto& file : world_files_by_time(save_dir))
        {
            add(SaveChoice{file.stem().string(), -1, {}, 0, false});
        }
    }
    return out;
}

bool import_into(const WorldFolder& world, const fs::path& save_dir, std::string_view slot, std::string& error)
{
    if (!copy_whole(save_dir / (slot_stem(slot) + ".sav"), world.save(), error))
    {
        return false;
    }
    std::error_code ec;
    const fs::path records = player_file(save_dir, slot);
    return !fs::is_regular_file(records, ec) || copy_whole(records, world.records(), error);
}

std::string free_slot_name(const fs::path& save_dir, std::string_view suffix)
{
    const std::string level = suffix.empty() ? std::string("DM") : std::string(suffix);
    std::error_code ec;
    for (int n = k_first_slot_number;; ++n)
    {
        std::string slot = std::format("AutoSave{}_{}", n, level);
        if (!fs::exists(save_dir / (slot + ".sav"), ec))
        {
            return slot;
        }
    }
}

void mark_active(const fs::path& root, std::string_view id)
{
    std::string error;
    write_file(active_marker(root), std::string(id) + "\n", error);
}

std::optional<std::string> active_world(const fs::path& root)
{
    auto text = read_file(active_marker(root));
    if (!text)
    {
        return std::nullopt;
    }
    while (!text->empty() && (text->back() == '\n' || text->back() == '\r' || text->back() == ' '))
    {
        text->pop_back();
    }
    return safe_id(*text) ? std::optional<std::string>(*text) : std::nullopt;
}

void clear_active(const fs::path& root)
{
    std::error_code ec;
    fs::remove(active_marker(root), ec);
}

std::string time_stamp()
{
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &now);
    return std::format("{:04}{:02}{:02}-{:02}{:02}{:02}", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
                       local.tm_hour, local.tm_min, local.tm_sec);
}

std::int64_t unix_now()
{
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace gsscoop::platform
