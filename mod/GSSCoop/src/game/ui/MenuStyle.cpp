#include "MenuStyle.h"

#include "MenuWidgets.h"
#include "common/Platform.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/PropertyText.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FProperty.hpp>
#include <Unreal/UObject.hpp>

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <format>
#include <optional>
#include <string>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FSlateColor: a specified linear colour, its use rule (0 = specified) and a shared pointer left null.
struct RawSlateColor
{
    float r, g, b, a;
    std::uint8_t rule;
    std::uint8_t pad[7];
    void* linked[2];
};
static_assert(sizeof(RawSlateColor) == 0x28);

struct Linear
{
    float r, g, b, a;
};

float to_linear(float c)
{
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

Linear srgb(std::uint32_t rgb, float alpha = 1.f)
{
    const auto channel = [&](int shift) { return to_linear(static_cast<float>((rgb >> shift) & 0xFF) / 255.f); };
    return {channel(16), channel(8), channel(0), alpha};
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

Linear kind_color(core::ToastKind kind)
{
    switch (kind)
    {
    case core::ToastKind::Error:
        return srgb(0xF87171);
    case core::ToastKind::Warning:
        return srgb(0xFACC15);
    default:
        return srgb(0xF4F4F5);
    }
}

// A flat fill in place of the engine's grey TextBox.png. A brush with no image draws its tint as a solid colour.
std::string fill(float r, float g, float b, float a)
{
    return std::format("(DrawAs=Image,TintColor=(SpecifiedColor=(R={:.6f},G={:.6f},B={:.6f},A={:.6f}),"
                       "ColorUseRule=UseColor_Specified),ResourceObject=None,ResourceName=\"\")",
                       r, g, b, a);
}

} // namespace

std::string with_font_size(std::string_view font_text, int size)
{
    std::string out(font_text);
    const auto at = out.find(",Size=");
    if (at == std::string::npos)
    {
        return out;
    }
    auto end = at + 6;
    while (end < out.size() && (std::isdigit(static_cast<unsigned char>(out[end])) || out[end] == '-'))
    {
        ++end;
    }
    return out.replace(at + 6, end - at - 6, std::to_string(size));
}

// Matches the menu's buttons: their font, white text, and the menu's dark fill (MainButtonBgColor is black
// at 0.15). The focused box takes a hint of the menu's orange highlight.
void style_code_box(UObject* text_box, UObject* template_button)
{
    UObject* text = template_button ? field_object(template_button, STR("ButtonText")) : nullptr;
    const auto font = read_text(text, "Font");
    if (!font)
    {
        log_warn("menu", "the menu buttons have no font to copy; the room code box keeps the default look");
        return;
    }
    constexpr const char* k_white = "(SpecifiedColor=(R=1.000000,G=1.000000,B=1.000000,A=1.000000),"
                                    "ColorUseRule=UseColor_Specified)";
    const std::string style =
        std::format("(BackgroundImageNormal={},BackgroundImageHovered={},BackgroundImageFocused={},"
                    "Padding=(Left=24.000000,Top=6.000000,Right=24.000000,Bottom=6.000000),Font={},"
                    "ForegroundColor={},BackgroundColor={})",
                    fill(0.f, 0.f, 0.f, 0.35f), fill(0.f, 0.f, 0.f, 0.5f), fill(0.938686f, 0.371238f, 0.016807f, 0.2f),
                    *font, k_white, k_white);
    // 4.27 keeps the old top-level Font and colours beside WidgetStyle, so both are set.
    const bool ok = write_text(text_box, "WidgetStyle", style);
    write_text(text_box, "Font", *font);
    write_text(text_box, "ForegroundColor", "(R=1.000000,G=1.000000,B=1.000000,A=1.000000)");
    if (!ok)
    {
        log_warn("menu", "could not restyle the room code box; it keeps the default look");
    }
}

void style_status_label(UObject* label, UObject* template_button)
{
    UObject* text = template_button ? field_object(template_button, STR("ButtonText")) : nullptr;
    if (const auto font = read_text(text, "Font"))
    {
        const int size = font_size(*font);
        write_text(label, "Font", size > 0 ? with_font_size(*font, size * 2 / 3) : *font);
    }
    write_text(label, "AutoWrapText", "True");  // a bitfield, which import text handles
}

void set_status_text(UObject* label, std::string_view text, core::ToastKind kind)
{
    set_text(label, platform::utf8_to_wide(text));
    const Linear c = kind_color(kind);
    RawSlateColor color{c.r, c.g, c.b, c.a, 0, {}, {}};
    FunctionCall set(label, STR("SetColorAndOpacity"));
    set.set("InColorAndOpacity", color);
    set.invoke();
    set_visible(label, !text.empty());
}

} // namespace gsscoop::game
