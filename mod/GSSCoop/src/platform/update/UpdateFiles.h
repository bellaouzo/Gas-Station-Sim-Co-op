#pragma once
// Putting a release's files into Mods/GSSCoop while the game runs. Windows won't overwrite or delete a loaded
// DLL but does let it be renamed, so each old file is renamed to <name>.old and the new one takes its name.
// The old files are also copied to a backup folder first, and anything that fails puts everything back.
// The .old files are deleted on the next start, when nothing holds them open.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace gsscoop::platform
{

struct NewFile
{
    std::string path; // under Mods/GSSCoop, with / between folders (core::mod_file_path)
    std::vector<std::uint8_t> bytes;
};

struct InstallResult
{
    bool ok{};
    std::string error;
};

// <Saved>\GSSCoop\updates for <Saved>\SaveGames; empty for an empty save_dir.
std::filesystem::path updates_dir(const std::filesystem::path& save_dir);

// backup-<version> in updates, or backup-<version>-2 and on if that is taken.
std::filesystem::path new_backup_dir(const std::filesystem::path& updates, const std::string& version);

// leftovers lists the .old files for remove_leftovers; it is written before any file is swapped.
InstallResult install_files(const std::filesystem::path& mod_dir, const std::vector<NewFile>& files,
                            const std::filesystem::path& backup_dir, const std::filesystem::path& leftovers);

// Deletes the .old files leftovers names, where the new file is in place. Where it isn't (the game closed
// halfway through a swap), the .old file is renamed back. Returns how many were handled. Never throws.
std::size_t remove_leftovers(const std::filesystem::path& mod_dir, const std::filesystem::path& leftovers);

// Deletes backup-* folders in updates past the newest keep. Never throws.
void prune_backups(const std::filesystem::path& updates, std::size_t keep);

} // namespace gsscoop::platform
