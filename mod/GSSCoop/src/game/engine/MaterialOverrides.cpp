#include "MaterialOverrides.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <cstring>
#include <string>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

struct RawLinearColor
{
    float r, g, b, a;
};

// UMaterialInstance.VectorParameterValues / ScalarParameterValues (Engine.hpp): FMaterialParameterInfo
// (FName first) at 0, the value at 0x10.
constexpr std::size_t k_value_offset = 0x10;
const ArrayLayout k_vectors{
    L"VectorParameterValues",
    0x30,
    {{L"ParameterInfo", 0x0, 0x10}, {L"ParameterValue", k_value_offset, sizeof(RawLinearColor)}}};
const ArrayLayout k_scalars{
    L"ScalarParameterValues", 0x24, {{L"ParameterInfo", 0x0, 0x10}, {L"ParameterValue", k_value_offset, 4}}};
const LayoutTable k_layout{"material overrides", {{L"/Script/Engine.MaterialInstance", {&k_vectors, &k_scalars}}}};

std::string name_at(const std::uint8_t* entry)
{
    FName name;
    std::memcpy(&name, entry, sizeof(name));
    return narrow(name.ToString());
}

} // namespace

bool check_material_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

core::MaterialLook read_material(UObject* mid)
{
    core::MaterialLook look;
    if (!mid)
    {
        return look;
    }
    if (const RawArray* vectors = k_vectors.array(mid))
    {
        for (std::int32_t i = 0; i < vectors->num && vectors->data; ++i)
        {
            const std::uint8_t* entry = k_vectors.entry(*vectors, i);
            RawLinearColor c{};
            std::memcpy(&c, entry + k_value_offset, sizeof(c));
            look.colors.push_back(core::PaintColor{name_at(entry), c.r, c.g, c.b, c.a});
        }
    }
    if (const RawArray* scalars = k_scalars.array(mid))
    {
        for (std::int32_t i = 0; i < scalars->num && scalars->data; ++i)
        {
            const std::uint8_t* entry = k_scalars.entry(*scalars, i);
            float value{};
            std::memcpy(&value, entry + k_value_offset, sizeof(value));
            look.scalars.push_back(core::PaintScalar{name_at(entry), value});
        }
    }
    return look;
}

std::size_t apply_material(UObject* mid, const core::MaterialLook& look)
{
    if (!mid)
    {
        return 0;
    }
    std::size_t applied = 0;
    for (const auto& c : look.colors)
    {
        const std::wstring wide = widen(c.name);
        FunctionCall call(mid, STR("SetVectorParameterValue"));
        if (call.set<FName>("ParameterName", FName(wide.c_str(), FNAME_Add)) &&
            call.set<RawLinearColor>("Value", RawLinearColor{c.r, c.g, c.b, c.a}) && call.invoke())
        {
            ++applied;
        }
    }
    for (const auto& s : look.scalars)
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
