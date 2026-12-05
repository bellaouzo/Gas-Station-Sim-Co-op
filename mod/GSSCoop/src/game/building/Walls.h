#pragma once
// Reads and paints walls (ACustomizationHousePart and its Blueprints). Game thread only.
#include "core/protocol/WallMessages.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// False, after one error line, if the walls' paint isn't laid out as expected.
bool check_wall_layout(std::string_view system);
bool is_wall(RC::Unreal::UObject* actor);
std::string wall_side_name(std::uint8_t side);
std::string paint_text(const core::WallPaint& paint);
// Every side listed in the wall's DynamicMaterials.
std::vector<std::pair<std::uint8_t, core::WallPaint>> wall_paint(RC::Unreal::UObject* wall);
// Through LoadWallColor, which the game uses when a save loads, then the exact values. False if the
// call failed or a wallpaper's material can't be found here.
bool paint_wall(RC::Unreal::UObject* wall, std::uint8_t side, const core::WallPaint& paint);
// The walls whose paint minigame (a CameraSnapPoint_C) is open on this machine.
std::vector<RC::Unreal::UObject*> walls_being_painted();

} // namespace gsscoop::game
