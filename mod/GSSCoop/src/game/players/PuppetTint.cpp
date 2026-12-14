#include "PuppetTint.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"

#include <array>
#include <cmath>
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

enum class Master
{
    // MM_Props: AlbedoHue multiplies AlbedoTexture, which is already coloured on these tops.
    Props,
    // Fabric_Master with "Use tint masks": mask1..3 colour the regions of a greyscale top.
    Fabric,
};

struct Top
{
    const char* look; // class name, no path
    const wchar_t* component;
    std::array<int, 2> slots;
    int slot_count;
    Master master;
};

// From the cooked meshes and material instances; the slots are the top's, never skin.
constexpr Top k_tops[] = {
    {"Customer_ma_Hoodie01_v01_C", STR("UpperBody_SMC"), {0, 0}, 1, Master::Props},
    {"Customer_fe_Tshirt02_v01_C", STR("UpperBody_SMC"), {0, 0}, 1, Master::Props},
    {"AIHuman_NBM_Male_BP_C", STR("LowerBody_SMC"), {3, 0}, 1, Master::Props},
    {"AIHuman_NBM_Female_BP_C", STR("UpperBody_SMC"), {1, 0}, 1, Master::Fabric},
    {"Customer_NBM_Ma_30_C", STR("UpperBody_SMC"), {1, 0}, 1, Master::Fabric},
    {"Customer_NBM_FE_12_C", STR("UpperBody_SMC"), {0, 1}, 2, Master::Fabric},
};

// MM_Props' default albedo, mid grey (129 sRGB). With it under AlbedoHue the top shows the colour itself
// instead of the colour times the top's own print.
constexpr const RC::CharType* k_grey_albedo =
    STR("/Game/Assets/Base/Shaders/source_files/Textures/Default/Grey_C.Grey_C");
constexpr float k_grey_linear = 0.22f;

float to_linear(float c)
{
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

RawLinearColor linear_color(std::uint32_t rgb, float scale)
{
    const auto channel = [&](int shift) {
        return to_linear(static_cast<float>((rgb >> shift) & 0xFF) / 255.f) * scale;
    };
    return {channel(16), channel(8), channel(0), 1.f};
}

const Top* top_of(const std::string& look)
{
    const std::string name = short_class_name(look);
    for (const Top& top : k_tops)
    {
        if (name == top.look)
        {
            return &top;
        }
    }
    return nullptr;
}

UObject* dynamic_material(UObject* component, int slot)
{
    // Makes one from the slot's material the first time, and returns the same one after that.
    FunctionCall call(component, STR("CreateDynamicMaterialInstance"));
    if (!call.set<std::int32_t>("ElementIndex", slot) || !call.invoke())
    {
        return nullptr;
    }
    return call.get<UObject*>("ReturnValue").value_or(nullptr);
}

bool set_color(UObject* mid, const wchar_t* name, const RawLinearColor& color)
{
    FunctionCall call(mid, STR("SetVectorParameterValue"));
    return call.set<FName>("ParameterName", FName(name, FNAME_Add)) && call.set<RawLinearColor>("Value", color) &&
           call.invoke();
}

bool set_texture(UObject* mid, const wchar_t* name, UObject* texture)
{
    FunctionCall call(mid, STR("SetTextureParameterValue"));
    return call.set<FName>("ParameterName", FName(name, FNAME_Add)) && call.set<UObject*>("Value", texture) &&
           call.invoke();
}

bool tint_slot(UObject* mid, Master master, std::uint32_t rgb)
{
    if (master == Master::Fabric)
    {
        // Set alike, the masks' blend order doesn't matter.
        const RawLinearColor color = linear_color(rgb, 1.f);
        bool ok = true;
        for (const wchar_t* mask : {STR("mask1"), STR("mask2"), STR("mask3")})
        {
            ok = set_color(mid, mask, color) && ok;
        }
        return ok;
    }
    UObject* grey = find_object_as<UObject>(k_grey_albedo);
    const bool flat = grey && set_texture(mid, STR("AlbedoTexture"), grey);
    return set_color(mid, STR("AlbedoHue"), linear_color(rgb, flat ? 1.f / k_grey_linear : 1.f));
}

} // namespace

std::size_t tint_puppet(UObject* character, const std::string& look, std::uint32_t rgb)
{
    const Top* top = top_of(look);
    UObject* component = top ? field_object(character, top->component) : nullptr;
    if (!component)
    {
        return 0;
    }
    std::size_t tinted = 0;
    for (int i = 0; i < top->slot_count; ++i)
    {
        UObject* mid = dynamic_material(component, top->slots[i]);
        if (mid && tint_slot(mid, top->master, rgb))
        {
            ++tinted;
        }
    }
    return tinted;
}

} // namespace gsscoop::game
