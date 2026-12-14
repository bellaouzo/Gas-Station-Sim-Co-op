#pragma once
// Keeps a client's own world saves out of co-op: they are backed up on join and put back before the
// next map loads. The game saves from native code we can't hook, so this works on the files.
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::platform
{

// Autosaves, manual saves and the slot list. Stats and achievement files are left alone.
bool is_world_save(std::string_view file_name);

// The engine's Saved folder name for a command line: "Saved", or "Saved_<suffix>" with
// -saveddirsuffix=<suffix>, keeping only letters, digits and _ as the engine does.
std::wstring saved_dir_name(std::wstring_view command_line);

// %LOCALAPPDATA%\GSS2\<saved_dir_name>\SaveGames, or empty if LOCALAPPDATA is not set.
std::filesystem::path default_save_dir();

// Of the folders restore() sets saves aside in (named by time: 20261213-195301, then -2, -3), those past the
// newest `keep`, oldest first. Other names are never listed.
std::vector<std::string> set_aside_to_remove(const std::vector<std::string>& names, std::size_t keep);

struct SaveGuardResult
{
    bool ok{true};
    int files{};     // backed up, or put back
    int set_aside{}; // saves written during co-op, moved out of the way instead of deleted
    std::string error;
};

class SaveGuard
{
  public:
    SaveGuard(std::filesystem::path save_dir, std::filesystem::path backup_dir);

    // A backup is waiting to be put back. Lives on disk, so a crash mid-session is recovered later.
    bool armed() const;
    // The backup belongs to another game instance that is still running (two instances on one PC
    // share the save folder). Only that instance may put it back.
    bool held_by_other_instance() const;
    // Backs up the world saves. Does nothing if a backup is already waiting: by then the saves may
    // already hold co-op state.
    SaveGuardResult arm();
    // Puts the backup back. Saves that changed or appeared since arm() go to set_aside_root().
    // On failure the backup stays armed so the next call retries.
    SaveGuardResult restore();
    // Armed, and the file is not one of the saves backed up: written or changed since arm(). restore()
    // sets these aside.
    bool changed_since_arm(const std::filesystem::path& file) const;

    std::filesystem::path set_aside_root() const { return m_backup_dir / "set-aside"; }
    // Deletes the set-aside folders past the newest `keep`. Returns how many went. Never throws.
    std::size_t prune_set_aside(std::size_t keep) const;

  private:
    std::filesystem::path files_dir() const { return m_backup_dir / "files"; }
    std::filesystem::path marker() const { return m_backup_dir / "armed"; }

    std::filesystem::path m_save_dir;
    std::filesystem::path m_backup_dir;
};

} // namespace gsscoop::platform
