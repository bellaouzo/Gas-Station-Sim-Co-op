#pragma once
// Co-op worlds on disk, apart from the single-player saves: <Saved>\GSSCoop\worlds\<id>\ holds world.txt
// (the world's facts), world.sav (the game's save of it) and players.txt (its player records). Every
// file is written to a .tmp and renamed. Nothing here touches SaveGames except to read from it and to
// write a world's save as a new slot that no file there has.
#include "SaveBackups.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::platform
{

struct WorldFolder
{
    std::string id;
    std::filesystem::path dir;
    std::string meta_text; // world.txt
    bool has_save{};

    std::filesystem::path save() const { return dir / "world.sav"; }
    std::filesystem::path records() const { return dir / "players.txt"; }
    std::filesystem::path meta() const { return dir / "world.txt"; }
};

// <Saved>\GSSCoop\worlds for <Saved>\SaveGames.
std::filesystem::path worlds_root(const std::filesystem::path& save_dir);
// Every folder with a world.txt, in no particular order.
std::vector<WorldFolder> list_worlds(const std::filesystem::path& root);
std::optional<WorldFolder> find_world(const std::filesystem::path& root, std::string_view id);

bool write_file(const std::filesystem::path& path, std::string_view text, std::string& error);
std::optional<std::string> read_file(const std::filesystem::path& path);
// Through a .tmp beside the target, keeping the source's write time.
bool copy_whole(const std::filesystem::path& from, const std::filesystem::path& to, std::string& error);

// A new folder named id (see core::make_world_id) holding world.txt.
std::optional<WorldFolder> create_world(const std::filesystem::path& root, const std::string& id,
                                        std::string_view meta_text, std::string& error);
// Removes the folder of id under root and nothing else.
bool delete_world(const std::filesystem::path& root, std::string_view id, std::string& error);

// A save that can start a world: one of the game's slots whose file is there.
struct SaveChoice
{
    std::string slot; // AutoSave37_DM
    std::int32_t days{-1};
    std::string level;
    std::int64_t real_time{}; // FDateTime ticks, 0 if not in the slot list
    bool has_records{};       // player records were kept beside it
};

// The rows of the slot list whose file is in save_dir, newest first; without rows, the files themselves.
std::vector<SaveChoice> importable_saves(const std::filesystem::path& save_dir, const std::vector<SlotRow>& rows);
// Copies <slot>.sav (and the records kept beside it) into world. The original is only read.
bool import_into(const WorldFolder& world, const std::filesystem::path& save_dir, std::string_view slot,
                 std::string& error);

// AutoSave<n>_<suffix> with n from 9001 up, the first no file in save_dir has.
std::string free_slot_name(const std::filesystem::path& save_dir, std::string_view suffix);

// The world whose save is a slot in SaveGames right now; kept on disk so a crash is cleaned up later.
void mark_active(const std::filesystem::path& root, std::string_view id);
std::optional<std::string> active_world(const std::filesystem::path& root);
void clear_active(const std::filesystem::path& root);

// Local time as yyyymmdd-hhmmss, and unix seconds.
std::string time_stamp();
std::int64_t unix_now();

} // namespace gsscoop::platform
