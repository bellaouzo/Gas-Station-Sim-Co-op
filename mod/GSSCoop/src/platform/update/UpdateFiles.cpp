#include "UpdateFiles.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>
#include <Windows.h>

namespace gsscoop::platform
{
namespace
{

namespace fs = std::filesystem;

fs::path suffixed(const fs::path& p, const char* suffix)
{
    fs::path out = p;
    out += suffix;
    return out;
}

// The path's parts are checked by core::mod_file_path; this keeps the result inside mod_dir regardless.
bool target_of(const fs::path& mod_dir, const std::string& rel, fs::path& out)
{
    out = mod_dir;
    std::size_t start = 0;
    while (start <= rel.size())
    {
        const std::size_t slash = rel.find('/', start);
        out /= rel.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (slash == std::string::npos)
        {
            break;
        }
        start = slash + 1;
    }
    const fs::path inner = out.lexically_normal().lexically_relative(mod_dir.lexically_normal());
    return !inner.empty() && *inner.begin() != "..";
}

bool write_all(const fs::path& path, const std::vector<std::uint8_t>& bytes)
{
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    out.close();
    return static_cast<bool>(out);
}

// Same folder, no replacing. A loaded DLL may be renamed this way.
bool rename_file(const fs::path& from, const fs::path& to)
{
    return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
}

struct Swap
{
    fs::path target;
    bool had_old{}; // target was renamed to .old
    bool placed{};  // the new file has the target's name
};

void undo(std::vector<Swap>& swaps)
{
    for (auto it = swaps.rbegin(); it != swaps.rend(); ++it)
    {
        if (it->placed)
        {
            rename_file(it->target, suffixed(it->target, ".new"));
        }
        if (it->had_old)
        {
            rename_file(suffixed(it->target, ".old"), it->target);
        }
    }
}

void remove_new_files(const std::vector<fs::path>& targets)
{
    std::error_code ec;
    for (const auto& t : targets)
    {
        fs::remove(suffixed(t, ".new"), ec);
    }
}

InstallResult swap_in(const std::vector<fs::path>& targets)
{
    std::vector<Swap> swaps;
    std::error_code ec;
    for (const auto& target : targets)
    {
        Swap s{target};
        const fs::path old = suffixed(target, ".old");
        std::string error;
        if (fs::exists(target, ec))
        {
            fs::remove(old, ec);
            s.had_old = rename_file(target, old);
            if (!s.had_old)
            {
                error = "could not move the old " + target.filename().string() + " aside";
            }
        }
        if (error.empty())
        {
            s.placed = rename_file(suffixed(target, ".new"), target);
            if (!s.placed)
            {
                error = "could not put the new " + target.filename().string() + " in place";
            }
        }
        swaps.push_back(s);
        if (!error.empty())
        {
            undo(swaps);
            return {false, error + "; nothing was changed"};
        }
    }
    return {true, {}};
}

} // namespace

fs::path updates_dir(const fs::path& save_dir)
{
    return save_dir.empty() ? fs::path{} : save_dir.parent_path() / "GSSCoop" / "updates";
}

fs::path new_backup_dir(const fs::path& updates, const std::string& version)
{
    std::string name = "backup-";
    for (const char c : version)
    {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' ||
                        c == '-' || c == '_';
        name += ok ? c : '_';
    }
    std::error_code ec;
    fs::path dir = updates / name;
    for (int n = 2; fs::exists(dir, ec) && n < 1000; ++n)
    {
        dir = updates / (name + "-" + std::to_string(n));
    }
    return dir;
}

InstallResult install_files(const fs::path& mod_dir, const std::vector<NewFile>& files, const fs::path& backup_dir,
                            const fs::path& leftovers)
{
    std::vector<fs::path> targets;
    for (const auto& f : files)
    {
        fs::path target;
        if (!target_of(mod_dir, f.path, target))
        {
            return {false, "refusing to write " + f.path + " outside the GSSCoop folder"};
        }
        targets.push_back(std::move(target));
    }
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        if (!write_all(suffixed(targets[i], ".new"), files[i].bytes))
        {
            remove_new_files(targets);
            return {false, "could not write " + files[i].path + " into the GSSCoop folder; nothing was changed"};
        }
    }
    std::error_code ec;
    std::ostringstream list;
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        if (!fs::exists(targets[i], ec))
        {
            continue;
        }
        const fs::path copy = backup_dir / "GSSCoop" / targets[i].lexically_relative(mod_dir);
        fs::create_directories(copy.parent_path(), ec);
        if (ec || !fs::copy_file(targets[i], copy, fs::copy_options::overwrite_existing, ec))
        {
            remove_new_files(targets);
            return {false, "could not back up " + files[i].path + "; nothing was changed"};
        }
        list << files[i].path << '\n';
    }
    fs::create_directories(leftovers.parent_path(), ec);
    std::ofstream(leftovers, std::ios::binary | std::ios::trunc) << list.str();
    InstallResult result = swap_in(targets);
    remove_new_files(targets);
    if (!result.ok)
    {
        fs::remove(leftovers, ec);
    }
    return result;
}

std::size_t remove_leftovers(const fs::path& mod_dir, const fs::path& leftovers)
{
    std::ifstream in(leftovers, std::ios::binary);
    if (!in)
    {
        return 0;
    }
    std::size_t handled = 0;
    bool all = true;
    std::string rel;
    std::error_code ec;
    while (std::getline(in, rel))
    {
        if (!rel.empty() && rel.back() == '\r')
        {
            rel.pop_back();
        }
        fs::path target;
        if (rel.empty() || !target_of(mod_dir, rel, target))
        {
            continue;
        }
        const fs::path old = suffixed(target, ".old");
        if (!fs::exists(old, ec))
        {
            continue;
        }
        const bool done = fs::exists(target, ec) ? fs::remove(old, ec) : rename_file(old, target);
        all = all && done;
        handled += done ? 1 : 0;
    }
    in.close();
    if (all)
    {
        fs::remove(leftovers, ec);
    }
    return handled;
}

void prune_backups(const fs::path& updates, std::size_t keep)
{
    std::error_code ec;
    std::vector<std::pair<fs::file_time_type, fs::path>> backups;
    for (const auto& entry : fs::directory_iterator(updates, ec))
    {
        if (entry.is_directory(ec) && entry.path().filename().string().starts_with("backup-"))
        {
            backups.emplace_back(entry.last_write_time(ec), entry.path());
        }
    }
    if (backups.size() <= keep)
    {
        return;
    }
    std::sort(backups.begin(), backups.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (std::size_t i = keep; i < backups.size(); ++i)
    {
        fs::remove_all(backups[i].second, ec);
    }
}

} // namespace gsscoop::platform
