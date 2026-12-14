#include "CashDeskStyle.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"

#include <array>
#include <cstdint>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

struct RawColor
{
    float r, g, b, a;
};
static_assert(sizeof(RawColor) == 0x10);

const Prop<std::int32_t> k_mesh_index{L"CurrentCashMeshIndex"};
const Prop<RawColor> k_color{L"CurrentCashColor"};
const Prop<UObject*> k_counter{L"SM_Counter"};
const Prop<UObject*> k_static_mesh{L"StaticMesh"};

const LayoutTable k_layout{"register styles changed with the hammer",
                           {{L"/Script/GSS2.CashShop", {&k_mesh_index, &k_color}},
                            {L"/Game/Blueprints/Buildings/CashShop_BP.CashShop_BP_C", {&k_counter}},
                            {L"/Script/Engine.StaticMeshComponent", {&k_static_mesh}}}};

// The counters by mesh index, as LoadCashAndColor picks them.
constexpr std::array<const wchar_t*, core::k_register_meshes> k_meshes{L"SM_Counter", L"SM_cashdesk_L1",
                                                                       L"SM_cashdesk_L2"};

std::optional<std::int32_t> shown_mesh(UObject* cash_desk)
{
    UObject* component = k_counter.object(cash_desk);
    UObject* mesh = component ? k_static_mesh.object(component) : nullptr;
    if (!mesh)
    {
        return std::nullopt;
    }
    const auto name = mesh->GetName();
    for (std::size_t i = 0; i < k_meshes.size(); ++i)
    {
        if (name == k_meshes[i])
        {
            return static_cast<std::int32_t>(i);
        }
    }
    return std::nullopt;
}

} // namespace

bool check_style_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

std::optional<core::RegisterStyle> read_style(UObject* cash_desk)
{
    const auto index = k_mesh_index.get(cash_desk);
    const auto color = k_color.get(cash_desk);
    if (!index || !color)
    {
        return std::nullopt;
    }
    const core::RegisterStyle style{shown_mesh(cash_desk).value_or(*index), color->r, color->g, color->b, color->a};
    return style.valid() ? std::optional<core::RegisterStyle>(style) : std::nullopt;
}

void keep_shown_mesh(UObject* cash_desk, const core::RegisterStyle& style)
{
    if (k_mesh_index.get(cash_desk).value_or(style.mesh) != style.mesh)
    {
        k_mesh_index.set(cash_desk, style.mesh);
    }
}

bool write_style(UObject* cash_desk, const core::RegisterStyle& style, std::string& why)
{
    if (!k_mesh_index.set(cash_desk, style.mesh) ||
        !k_color.set(cash_desk, RawColor{style.r, style.g, style.b, style.a}))
    {
        why = "no CurrentCashMeshIndex or CurrentCashColor";
        return false;
    }
    FunctionCall load(cash_desk, STR("LoadCashAndColor"));
    if (!load.invoke())
    {
        why = "LoadCashAndColor failed";
        return false;
    }
    if (const auto shown = shown_mesh(cash_desk); shown && *shown != style.mesh)
    {
        why = "LoadCashAndColor left the old counter";
        return false;
    }
    return true;
}

} // namespace gsscoop::game
