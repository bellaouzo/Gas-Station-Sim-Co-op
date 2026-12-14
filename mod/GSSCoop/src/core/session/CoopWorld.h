#pragma once
// Co-op worlds: a host's co-op games, kept apart from its single-player saves (docs/systems/save.md,
// "Implemented: co-op worlds"). The facts about one world, its file text, and the text the menu shows.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

struct WorldMeta
{
    std::string name;
    std::string map; // the level, DemoMapka; empty until known
    std::optional<std::int32_t> day;
    std::optional<std::int64_t> money;     // whole dollars
    std::vector<std::string> players;      // everyone who played in it, in the order first seen
    std::vector<std::string> last_players; // who played in its last session
    std::int64_t created{};                // unix seconds
    std::int64_t last_played{};            // unix seconds
    std::string imported_from;             // the single-player save it started from
    std::string slot;                      // the game's save slot its save last came from
};

// key=value lines; one player= line per player.
std::string format_world_meta(const WorldMeta& meta);
// Lines it can't read are skipped.
WorldMeta parse_world_meta(std::string_view text);

// Newest played or made first.
bool played_before(const WorldMeta& a, const WorldMeta& b);

constexpr std::size_t k_max_world_name = 40;
// Spaces trimmed, line breaks and other control characters dropped, cut to k_max_world_name characters
// (UTF-8 aware). Empty if nothing is left.
std::string clean_world_name(std::string_view typed);
// "Co-op world N" with the lowest N not taken.
std::string free_world_name(const std::vector<std::string>& taken);
// A world's folder name: 1 to 40 letters, digits and dashes.
bool valid_world_id(std::string_view id);
// stamp (yyyymmdd-hhmmss), then -2, -3 while taken.
std::string make_world_id(std::string_view stamp, const std::function<bool(const std::string&)>& taken);
// Adds the names not in list yet, keeping its order.
void add_names(std::vector<std::string>& list, const std::vector<std::string>& names);

// The level a save file's suffix stands for: DM is DemoMapka. Empty when unknown.
std::string level_for_suffix(std::string_view suffix);
// "/Game/DriveableCar_basic/Maps/DemoMapka.DemoMapka" as "DemoMapka".
std::string short_level(std::string_view level);

std::string money_text(std::int64_t dollars); // $4,310
// "Sam", "Sam and Joel", "Ann, Sam and Joel"; past four names "A, B, C and 2 more".
std::string names_text(const std::vector<std::string>& names);
std::string ago_text(std::int64_t seconds); // just now, 5 minutes ago, yesterday, 3 days ago
std::string map_text(std::string_view map); // base map for DemoMapka
// FDateTime ticks (100 ns since year 1) as "13 Dec 19:53"; empty if out of range.
std::string date_text(std::int64_t ticks);

// The line under a world's button: "Base map, day 12, $4,310. Played by Sam and Joel 2 hours ago."
std::string world_detail(const WorldMeta& meta, bool has_save, std::int64_t now);
// For the log: "'Station' (day 12, $4,310, last played by Sam and Joel)".
std::string world_log_text(const WorldMeta& meta);

// One line of a list on the co-op screen.
struct MenuRow
{
    std::string id; // a world's id, or a save's slot
    std::string label;
    std::string detail;
    bool usable{true}; // a world with a save to load
};

} // namespace gsscoop::core
