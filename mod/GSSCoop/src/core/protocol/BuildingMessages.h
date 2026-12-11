#pragma once
// Building levels, bought maps and the sublevels they stream (docs/protocol.md); part of the Message variant.
#include "core/Types.h"
#include "MsgType.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

inline constexpr std::int32_t k_max_building_level = 1000;
// A list on the wire holds at most 255 entries.
inline constexpr std::size_t k_max_hidden_decorations = 255;

struct BuildingLevelMsg
{
    static constexpr MsgType k_type = MsgType::BuildingLevel;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId building{k_no_entity};
    std::int32_t level{};
    bool upgrade{}; // the host just raised it; false for a joiner's snapshot

    static constexpr auto k_fields =
        std::tuple{&BuildingLevelMsg::building, &BuildingLevelMsg::level, &BuildingLevelMsg::upgrade};
    bool valid() const { return building != k_no_entity && level >= 0 && level <= k_max_building_level; }
};

// A name in AGSSGameState.UnlockedMaps: a bought sector, decoration or camper.
struct MapUnlockedMsg
{
    static constexpr MsgType k_type = MsgType::MapUnlocked;
    static constexpr Direction k_dir = Direction::ToClient;
    std::string map;
    bool live{}; // bought just now; false for a joiner's snapshot

    static constexpr auto k_fields = std::tuple{&MapUnlockedMsg::map, &MapUnlockedMsg::live};
    bool valid() const { return !map.empty(); }
};

// Whether the host wants a purchase sublevel loaded and shown. level is the short package name.
struct LevelStateMsg
{
    static constexpr MsgType k_type = MsgType::LevelState;
    static constexpr Direction k_dir = Direction::ToClient;
    std::string level;
    bool loaded{};
    bool visible{};

    static constexpr auto k_fields = std::tuple{&LevelStateMsg::level, &LevelStateMsg::loaded, &LevelStateMsg::visible};
    bool valid() const { return !level.empty() && (loaded || !visible); }
};

// AGSSGameState.DecorationsHidden: owned decorations the players hid, sorted.
struct DecorationsHiddenMsg
{
    static constexpr MsgType k_type = MsgType::DecorationsHidden;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<std::string> maps;

    static constexpr auto k_fields = std::tuple{&DecorationsHiddenMsg::maps};
    bool valid() const
    {
        return maps.size() <= k_max_hidden_decorations &&
               std::all_of(maps.begin(), maps.end(), [](const std::string& m) { return !m.empty(); });
    }
};

} // namespace gsscoop::core
