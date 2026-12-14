#pragma once
// Whole-folder copies of SaveGames kept beside it as SaveGames_backup_<yyyymmdd>-<label>, and putting
// one of them back. The Host tools' test save restore uses these.
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::platform
{

struct SaveBackup
{
    std::string folder; // SaveGames_backup_20261202-before-garage
    std::string date;   // 20261202, empty if the name has none
    std::string label;  // before-garage
};

std::optional<SaveBackup> parse_backup_name(std::string_view folder);
// Every backup folder beside save_dir, sorted by name (oldest date first).
std::vector<SaveBackup> list_backups(const std::filesystem::path& save_dir);
// A folder name beside save_dir that doesn't exist yet: SaveGames_backup_<date>-<label>, then -2, -3...
std::string free_backup_name(const std::filesystem::path& save_dir, std::string_view date, std::string_view label);
// Today's local date as yyyymmdd.
std::string today_text();

struct SaveCopy
{
    std::filesystem::path path; // the new backup folder
    std::string error;          // empty on success
};

// Copies save_dir to a new backup folder beside it. Nothing to copy is not an error.
SaveCopy back_up_saves(const std::filesystem::path& save_dir, std::string_view date, std::string_view label);

// Makes save_dir a copy of the backup folder. The backup is only read. The old saves are removed only
// after the copy is in place; on failure save_dir is left as it was. Returns why not, or empty.
std::string replace_saves(const std::filesystem::path& save_dir, const std::filesystem::path& backup);

// One row of the game's slot list (USaveSlot.SavedSlotStruct).
struct SlotRow
{
    std::string name;         // GameMapName, the file stem: AutoSave13_DM
    std::int32_t index{};     // IndexSlot
    std::int64_t real_time{}; // RealTime, FDateTime ticks
    std::int32_t days{-1};    // GameTime.Days, -1 if unread
    std::string level;        // LevelName: DemoMapka
};

struct SlotPick
{
    std::string name;
    std::string why;
};

// The save Continue should load from save_dir: the newest row of the slot list whose file is there, else
// the newest world file on disk. None when there is no world save at all.
std::optional<SlotPick> pick_restored_slot(const std::filesystem::path& save_dir, const std::vector<SlotRow>& rows);

} // namespace gsscoop::platform
