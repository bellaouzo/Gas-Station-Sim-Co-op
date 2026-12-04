#include "SaveBackups.h"

#include "WorldSave.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <format>
#include <system_error>

namespace gsscoop::platform
{
namespace
{

namespace fs = std::filesystem;

constexpr std::string_view k_prefix = "SaveGames_backup_";

std::string error_text(const char* what, const std::error_code& ec)
{
    return std::format("{}: {}", what, ec.message());
}

} // namespace

std::optional<SaveBackup> parse_backup_name(std::string_view folder)
{
    if (!folder.starts_with(k_prefix) || folder.size() == k_prefix.size())
    {
        return std::nullopt;
    }
    SaveBackup out;
    out.folder = std::string(folder);
    std::string_view rest = folder.substr(k_prefix.size());
    const bool dated = rest.size() >= 8 && std::all_of(rest.begin(), rest.begin() + 8, [](char c) {
                           return std::isdigit(static_cast<unsigned char>(c)) != 0;
                       });
    if (dated && (rest.size() == 8 || rest[8] == '-'))
    {
        out.date = std::string(rest.substr(0, 8));
        rest = rest.size() > 9 ? rest.substr(9) : std::string_view{};
    }
    out.label = rest.empty() ? out.date : std::string(rest);
    return out;
}

std::vector<SaveBackup> list_backups(const fs::path& save_dir)
{
    std::vector<SaveBackup> out;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(save_dir.parent_path(), ec))
    {
        if (!entry.is_directory(ec))
        {
            continue;
        }
        if (auto backup = parse_backup_name(entry.path().filename().string()))
        {
            out.push_back(std::move(*backup));
        }
    }
    std::sort(out.begin(), out.end(), [](const SaveBackup& a, const SaveBackup& b) { return a.folder < b.folder; });
    return out;
}

std::string free_backup_name(const fs::path& save_dir, std::string_view date, std::string_view label)
{
    const std::string base = std::format("{}{}-{}", k_prefix, date, label);
    std::string name = base;
    std::error_code ec;
    for (int n = 2; fs::exists(save_dir.parent_path() / name, ec); ++n)
    {
        name = std::format("{}-{}", base, n);
    }
    return name;
}

std::string today_text()
{
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &now);
    return std::format("{:04}{:02}{:02}", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

SaveCopy back_up_saves(const fs::path& save_dir, std::string_view date, std::string_view label)
{
    SaveCopy out;
    out.path = save_dir.parent_path() / free_backup_name(save_dir, date, label);
    std::error_code ec;
    if (!fs::exists(save_dir, ec))
    {
        fs::create_directories(out.path, ec);
        return out;
    }
    fs::copy(save_dir, out.path, fs::copy_options::recursive, ec);
    if (ec)
    {
        out.error = error_text("copying the current saves failed", ec);
    }
    return out;
}

std::string replace_saves(const fs::path& save_dir, const fs::path& backup)
{
    std::error_code ec;
    if (!fs::is_directory(backup, ec))
    {
        return "the backup folder doesn't exist: " + backup.string();
    }
    const fs::path incoming = save_dir.parent_path() / "SaveGames_restoring";
    const fs::path outgoing = save_dir.parent_path() / "SaveGames_replaced";
    fs::remove_all(incoming, ec);
    fs::remove_all(outgoing, ec);
    fs::copy(backup, incoming, fs::copy_options::recursive, ec);
    if (ec)
    {
        fs::remove_all(incoming, ec);
        return error_text("copying the backup failed", ec);
    }
    const bool had_saves = fs::exists(save_dir, ec);
    if (had_saves)
    {
        fs::rename(save_dir, outgoing, ec);
        if (ec)
        {
            const std::string why = error_text("SaveGames is in use", ec);
            fs::remove_all(incoming, ec);
            return why;
        }
    }
    fs::rename(incoming, save_dir, ec);
    if (ec)
    {
        const std::string why = error_text("putting the backup in place failed", ec);
        if (had_saves)
        {
            fs::rename(outgoing, save_dir, ec);
        }
        return why;
    }
    fs::remove_all(outgoing, ec);
    return {};
}

std::optional<SlotPick> pick_restored_slot(const fs::path& save_dir, const std::vector<SlotRow>& rows)
{
    const SlotRow* best = nullptr;
    int missing = 0;
    std::error_code ec;
    for (const auto& row : rows)
    {
        if (row.name.empty() || !fs::is_regular_file(save_dir / (row.name + ".sav"), ec))
        {
            ++missing;
            continue;
        }
        if (!best || row.real_time > best->real_time || (row.real_time == best->real_time && row.index > best->index))
        {
            best = &row;
        }
    }
    if (best)
    {
        return SlotPick{best->name, std::format("newest of {} slots in the save list", rows.size())};
    }
    const auto newest = pick_host_save(save_dir, fs::file_time_type::min(), {});
    if (!newest)
    {
        return std::nullopt;
    }
    return SlotPick{newest->stem().string(),
                    std::format("newest file; none of the {} slots in the save list has its file ({} missing)",
                                rows.size(), missing)};
}

} // namespace gsscoop::platform
