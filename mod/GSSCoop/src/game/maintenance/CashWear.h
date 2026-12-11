#pragma once
// Reading and setting a register's (ACashShop) durability in place, for RegisterWearShare. Game thread only.
#include "core/sync/RegisterWearSync.h"

#include <optional>
#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

bool check_wear_layout(std::string_view system);
std::optional<core::RegisterWear> read_wear(RC::Unreal::UObject* station);

struct WearApplied
{
    bool written{};
    bool redrawn{};       // DurabilityUpdate ran
    bool dirtier{};       // the value fell, so it ran with DirtyEffect, as a scan does
    std::string critical; // the critical-level event called, if the flag changed
};

// Writes the values, then calls DurabilityUpdate so the dirt shows, and the critical-level event the
// game's own wear or sponge would have fired when the flag flips.
WearApplied apply_wear(RC::Unreal::UObject* station, const core::RegisterWear& wear);

} // namespace gsscoop::game
