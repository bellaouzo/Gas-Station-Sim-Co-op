#pragma once
// The sublevel part of the desync check (docs/systems/desync.md, "Sublevels").
#include "BuildingSync.h"
#include "core/protocol/DigestMessages.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// One LevelStreamingDynamic entry as this machine's world has it.
struct LevelReading
{
    std::string package; // "/Game/Maps/Sublevels/Garage_lvl1"
    StreamState state;
};

// Base game levels only (DLC plugins mount outside /Game, and the other machine may not own them), and none
// of the levels each machine streams for itself: quest zones and cutscene levels.
bool counts_in_level_set(std::string_view package);

// The counted levels that are loaded, by short name, sorted without case. A name seen twice is kept once.
std::vector<LevelShown> level_set(const std::vector<LevelReading>& readings);
std::uint32_t digest_levels(const std::vector<LevelShown>& set);

struct LevelDiff
{
    std::vector<LevelShown> host_only;   // loaded on the host, not here
    std::vector<std::string> local_only; // loaded here, not on the host
    std::vector<LevelShown> shown;       // loaded on both but shown on one only; the host's visibility

    bool empty() const { return host_only.empty() && local_only.empty() && shown.empty(); }
};

// Both sets as level_set returns them.
LevelDiff diff_levels(const std::vector<LevelShown>& host, const std::vector<LevelShown>& local);
// "loaded only on the host: A, B; loaded only here: C"
std::string describe(const LevelDiff& diff);
// What a client applies to make its set the host's.
std::vector<LevelStateMsg> level_fixes(const LevelDiff& diff);

} // namespace gsscoop::core
