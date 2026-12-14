#pragma once
// The save files a client joins with: the host picks the one that holds its world, the client writes it
// beside its own (backed up by SaveGuard) and loads it.
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::platform
{

// Autosaves and manual saves, without the slot list.
bool is_world_file(std::string_view file_name);
// "DM" for AutoSave12_DM.sav: which level a save is for.
std::string level_suffix(std::string_view file_name);

// The autosaves and manual saves in dir, newest first.
std::vector<std::filesystem::path> world_files_by_time(const std::filesystem::path& dir);

// What Continue needs: the slot list and at least one world save.
bool has_loadable_save(const std::filesystem::path& dir);

// The save holding the world the host is playing: the newest one written since it was loaded (an
// autosave), else the one it was loaded from. None for a new game that hasn't saved yet: an older file
// is some other world.
std::optional<std::filesystem::path> pick_host_save(const std::filesystem::path& dir,
                                                    std::filesystem::file_time_type loaded_at,
                                                    std::string_view loaded_slot);

// Empty on failure or when the file is larger than max_size.
std::vector<std::uint8_t> read_save(const std::filesystem::path& path, std::uintmax_t max_size);

// The slot the client loads the host's save from: the host's file name when it is a plain world save
// (so SaveGuard covers it), else AutoSave1 for the same level.
std::string join_slot_name(std::string_view host_file);

struct WorldWrite
{
    int files{};       // the slot's file and every one written over
    std::string slot;  // join_slot_name(host_file), without .sav
    std::string error; // empty on success
};

// Writes data as <slot>.sav, then over every other world save for the same level, so the menu's Continue
// loads the host's world too whichever it picks.
WorldWrite write_host_save(const std::filesystem::path& dir, std::span<const std::uint8_t> data,
                           std::string_view host_file);

} // namespace gsscoop::platform
