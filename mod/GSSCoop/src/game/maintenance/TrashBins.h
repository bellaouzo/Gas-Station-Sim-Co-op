#pragma once
// Reads and changes trash bins (ATrashBin and its Blueprints). Game thread only.
#include "core/sync/BinSync.h"

#include <cstddef>
#include <string>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

bool is_bin(RC::Unreal::UObject* actor);
// live trash bins in the world, named or not
std::size_t count_bins();
std::string bin_level_text(const core::BinLevel& level);
core::BinLevel bin_level(RC::Unreal::UObject* bin);
// Through the bin's own calls where it can, so it redraws (full mesh, sound), then the exact values.
void set_bin_level(RC::Unreal::UObject* bin, const core::BinLevel& level);
// Writes the values only, with no redraw.
void write_bin_level(RC::Unreal::UObject* bin, const core::BinLevel& level);
bool empty_bin(RC::Unreal::UObject* bin);
bool fill_bin(RC::Unreal::UObject* bin, float amount, bool ignore_limit);
bool holds_trash_bag(RC::Unreal::UObject* pawn);
// The player's click on a small bin, as the bag tool makes it.
bool click_bin(RC::Unreal::UObject* bin, RC::Unreal::UObject* pawn, RC::Unreal::UObject* component);

} // namespace gsscoop::game
