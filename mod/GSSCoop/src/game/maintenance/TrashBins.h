#pragma once
// Reads and changes trash bins (ATrashBin and its Blueprints). Game thread only.
#include "core/sync/BinSync.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// The bin fields read here; false and one error line if the game's differ.
bool check_bin_layout(std::string_view system);
bool is_bin(RC::Unreal::UObject* actor);
// live trash bins in the world, named or not
std::size_t count_bins();
std::string bin_level_text(const core::BinLevel& level);
core::BinLevel bin_level(RC::Unreal::UObject* bin);
// Through the bin's own calls, so it redraws (fill mesh, sound), then the exact values. Returns the fill
// percent the native call reported, if it took the change.
std::optional<float> set_bin_level(RC::Unreal::UObject* bin, const core::BinLevel& level);
// Runs the Blueprint's redraw event, OnTrashBinCapacityUpdated, with the given values.
bool redraw_bin(RC::Unreal::UObject* bin, float capacity, float percent);
// The fill percent (0 to 100) the native would report for this capacity.
float bin_percent(RC::Unreal::UObject* bin, float capacity);
// The small bin's fill mesh (SM_Trashbin_open's mesh, SM_Trashbin_lvl1 to 4); empty for the container.
std::string bin_look(RC::Unreal::UObject* bin);
// Writes the values only, with no redraw.
void write_bin_level(RC::Unreal::UObject* bin, const core::BinLevel& level);
bool empty_bin(RC::Unreal::UObject* bin);
bool fill_bin(RC::Unreal::UObject* bin, float amount, bool ignore_limit);
bool holds_trash_bag(RC::Unreal::UObject* pawn);
// The player's click on a small bin, as the bag tool makes it.
bool click_bin(RC::Unreal::UObject* bin, RC::Unreal::UObject* pawn, RC::Unreal::UObject* component);

} // namespace gsscoop::game
