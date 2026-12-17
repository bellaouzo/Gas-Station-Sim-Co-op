#include "MenuStyleParts.h"

#include "game/engine/PropertyText.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <format>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FProperty.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr Linear k_shadow{0.f, 0.f, 0.f, 0.8f};

float to_linear(float c)
{
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

} // namespace

Linear linear(Color c)
{
    return {to_linear(c.r), to_linear(c.g), to_linear(c.b), c.a};
}

std::optional<std::string> read_text(UObject* obj, const char* name)
{
    FProperty* prop = obj ? find_property(obj, name) : nullptr;
    if (!prop)
    {
        return std::nullopt;
    }
    return export_text(prop, prop->ContainerPtrToValuePtr<void>(obj), obj);
}

bool write_text(UObject* obj, const char* name, std::string_view text)
{
    FProperty* prop = obj ? find_property(obj, name) : nullptr;
    return prop && import_text(prop, prop->ContainerPtrToValuePtr<void>(obj), text, obj);
}

int font_size(std::string_view font_text)
{
    const auto at = font_text.find(",Size=");
    return at == std::string_view::npos ? 0 : std::atoi(std::string(font_text.substr(at + 6)).c_str());
}

// A flat fill in place of the engine's grey TextBox.png. A brush with no image draws its tint as a solid colour.
std::string fill(float r, float g, float b, float a)
{
    return std::format("(DrawAs=Image,TintColor=(SpecifiedColor=(R={:.6f},G={:.6f},B={:.6f},A={:.6f}),"
                       "ColorUseRule=UseColor_Specified),ResourceObject=None,ResourceName=\"\")",
                       r, g, b, a);
}

std::string slate_color(Linear c)
{
    return std::format("(SpecifiedColor=(R={:.6f},G={:.6f},B={:.6f},A={:.6f}),ColorUseRule=UseColor_Specified)", c.r,
                       c.g, c.b, c.a);
}

void set_shadow(UObject* text, float offset)
{
    call_with(text, STR("SetShadowOffset"), "InShadowOffset", std::array<float, 2>{offset, offset});
    call_with(text, STR("SetShadowColorAndOpacity"), "InShadowColorAndOpacity", k_shadow);
}

} // namespace gsscoop::game
