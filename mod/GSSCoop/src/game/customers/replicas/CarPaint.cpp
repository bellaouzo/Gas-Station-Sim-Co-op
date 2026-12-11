#include "CarPaint.h"

#include "game/engine/MaterialOverrides.h"
#include "game/engine/Prop.h"

#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Prop<UObject*> k_paint{L"DynamicMaterial"};

} // namespace

bool check_paint_layout(std::string_view system)
{
    return check_material_layout(system);
}

void read_paint(UObject* vehicle, core::CustomerSpawnMsg& spawn)
{
    core::MaterialLook look = read_material(k_paint.object(vehicle));
    spawn.paint_colors = std::move(look.colors);
    spawn.paint_scalars = std::move(look.scalars);
}

std::size_t apply_paint(UObject* vehicle, const std::vector<core::PaintColor>& colors,
                        const std::vector<core::PaintScalar>& scalars)
{
    return apply_material(k_paint.object(vehicle), core::MaterialLook{colors, scalars});
}

} // namespace gsscoop::game
