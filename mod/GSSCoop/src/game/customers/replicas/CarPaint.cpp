#include "CarPaint.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"

#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

#include <cstring>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// UMaterialInstance.VectorParameterValues / ScalarParameterValues (Engine.hpp): FMaterialParameterInfo
// (FName first) at 0, the value at 0x10.
constexpr std::size_t k_vector_stride = 0x30;
constexpr std::size_t k_scalar_stride = 0x24;
constexpr std::size_t k_value_offset = 0x10;

struct RawLinearColor
{
    float r, g, b, a;
};

UObject* paint_material(UObject* vehicle)
{
    auto** mid = vehicle ? vehicle->GetValuePtrByPropertyNameInChain<UObject*>(STR("DynamicMaterial")) : nullptr;
    return mid && *mid && !(*mid)->IsUnreachable() ? *mid : nullptr;
}

std::string name_at(const std::uint8_t* entry)
{
    FName name;
    std::memcpy(&name, entry, sizeof(name));
    return narrow(name.ToString());
}

} // namespace

void read_paint(UObject* vehicle, core::CustomerSpawnMsg& spawn)
{
    UObject* mid = paint_material(vehicle);
    if (!mid)
    {
        return;
    }
    if (const auto* vectors = mid->GetValuePtrByPropertyNameInChain<RawArray>(STR("VectorParameterValues")))
    {
        for (std::int32_t i = 0; i < vectors->num && vectors->data; ++i)
        {
            const std::uint8_t* entry = vectors->data + i * k_vector_stride;
            RawLinearColor c{};
            std::memcpy(&c, entry + k_value_offset, sizeof(c));
            spawn.paint_colors.push_back(core::PaintColor{name_at(entry), c.r, c.g, c.b, c.a});
        }
    }
    if (const auto* scalars = mid->GetValuePtrByPropertyNameInChain<RawArray>(STR("ScalarParameterValues")))
    {
        for (std::int32_t i = 0; i < scalars->num && scalars->data; ++i)
        {
            const std::uint8_t* entry = scalars->data + i * k_scalar_stride;
            float value{};
            std::memcpy(&value, entry + k_value_offset, sizeof(value));
            spawn.paint_scalars.push_back(core::PaintScalar{name_at(entry), value});
        }
    }
}

std::size_t apply_paint(UObject* vehicle, const std::vector<core::PaintColor>& colors,
                        const std::vector<core::PaintScalar>& scalars)
{
    UObject* mid = paint_material(vehicle);
    if (!mid)
    {
        return 0;
    }
    std::size_t applied = 0;
    for (const auto& c : colors)
    {
        const std::wstring wide = widen(c.name);
        FunctionCall call(mid, STR("SetVectorParameterValue"));
        if (call.set<FName>("ParameterName", FName(wide.c_str(), FNAME_Add)) &&
            call.set<RawLinearColor>("Value", RawLinearColor{c.r, c.g, c.b, c.a}) && call.invoke())
        {
            ++applied;
        }
    }
    for (const auto& s : scalars)
    {
        const std::wstring wide = widen(s.name);
        FunctionCall call(mid, STR("SetScalarParameterValue"));
        if (call.set<FName>("ParameterName", FName(wide.c_str(), FNAME_Add)) && call.set<float>("Value", s.value) &&
            call.invoke())
        {
            ++applied;
        }
    }
    return applied;
}

} // namespace gsscoop::game
