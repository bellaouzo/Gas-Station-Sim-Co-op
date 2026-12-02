#pragma once
// The save files a client joins with: the host picks the one that holds its world, the client writes it
// over its own (backed up by SaveGuard) and loads it with the menu's Continue.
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

// What Continue needs: the slot list and at least one world save.
bool has_loadable_save(const std::filesystem::path& dir);

// The save holding the world the host is playing: the newest one written since it was loaded (an
// autosave), else the one it loaded, else simply the newest.
std::optional<std::filesystem::path> pick_host_save(const std::filesystem::path& dir,
                                                    std::filesystem::file_time_type loaded_at,
                                                    std::string_view loaded_slot);

// Empty on failure or when the file is larger than max_size.
std::vector<std::uint8_t> read_save(const std::filesystem::path& path, std::uintmax_t max_size);

struct WorldWrite
{
    int files{};
    std::string error;  // empty on success
};

// Writes data over every world save for the same level as host_file, so whichever one Continue picks
// loads the host's world. Fails if there is none.
WorldWrite write_over_world_saves(const std::filesystem::path& dir, std::span<const std::uint8_t> data,
                                  std::string_view host_file);

} // namespace gsscoop::platform
