#pragma once
// A customer car's paint: the parameters its BeginPlay (SetupCarColors) set on the car's DynamicMaterial.
// Game thread only.
#include "core/protocol/CustomerMessages.h"

#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// False, after one error line, if the paint arrays aren't laid out as expected; they are skipped then.
bool check_paint_layout(std::string_view system);

// Copies every colour and scalar override of the car's paint material into `spawn`.
void read_paint(RC::Unreal::UObject* vehicle, core::CustomerSpawnMsg& spawn);

// Sets them on another car's paint material. Returns how many were applied.
std::size_t apply_paint(RC::Unreal::UObject* vehicle, const std::vector<core::PaintColor>& colors,
                        const std::vector<core::PaintScalar>& scalars);

} // namespace gsscoop::game
