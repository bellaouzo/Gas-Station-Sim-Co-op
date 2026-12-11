#pragma once
// Reading and setting the overridden parameters of a UMaterialInstanceDynamic. Game thread only.
#include "core/protocol/MaterialParams.h"

#include <cstddef>
#include <string_view>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// False, after one error line, if UMaterialInstance's parameter arrays aren't laid out as expected.
bool check_material_layout(std::string_view system);

// Every colour and scalar override of `mid`; empty for null.
core::MaterialLook read_material(RC::Unreal::UObject* mid);

// Sets them on `mid`. Returns how many were applied.
std::size_t apply_material(RC::Unreal::UObject* mid, const core::MaterialLook& look);

} // namespace gsscoop::game
