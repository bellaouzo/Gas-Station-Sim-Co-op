#pragma once
// The host's player records beside its saves: SaveGames\GSSCoop\players\<slot>.txt, one per world save.
// Every save writes a new numbered file, so each save gets a copy of the records under its own name, and
// the copy of whichever save is loaded later is the one read.
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace gsscoop::platform
{

// "AutoSave17_DM" for "AutoSave17_DM", "AutoSave17_DM.sav" or a path to it; empty for an empty slot.
std::string slot_stem(std::string_view slot);

std::filesystem::path player_file(const std::filesystem::path& save_dir, std::string_view slot);

// The world save the game wrote last, as a slot name; nullopt without one.
std::optional<std::string> newest_world_slot(const std::filesystem::path& save_dir);

// Written whole or not at all. False with error set on failure.
bool write_player_file(const std::filesystem::path& save_dir, std::string_view slot, std::string_view text,
                       std::string& error);
// nullopt when the slot has no records.
std::optional<std::string> read_player_file(const std::filesystem::path& save_dir, std::string_view slot);

// Removes the records of saves that are no longer there (the game keeps five autosaves); returns how many.
int prune_player_files(const std::filesystem::path& save_dir);

} // namespace gsscoop::platform
