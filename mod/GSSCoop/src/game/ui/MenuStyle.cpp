#include "MenuStyle.h"

#include "common/Platform.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/PropertyText.h"
#include "game/engine/ReplicaSpawn.h"
#include "hud/HudStyle.h"
#include "MenuWidgets.h"

#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <optional>
#include <string>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FProperty.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

struct Linear
{
    float r, g, b, a;
};

float to_linear(float c)
{
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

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

// FSlateChildSize
struct ChildSize
{
    float value;
    std::uint8_t rule; // ESlateSizeRule: 0 automatic, 1 fill
    std::uint8_t pad[3];
};
static_assert(sizeof(ChildSize) == 8);

// Sizes follow the HUD's toasts: a 3 px accent, then 16 px to the text.
constexpr float k_accent_width = 3.f;
constexpr std::array<float, 4> k_text_padding{13.f, 8.f, 16.f, 8.f}; // FMargin: left, top, right, bottom
constexpr std::uint8_t k_v_align_center = 2;                         // EVerticalAlignment::VAlign_Center

UObject* make_widget(UObject* tree, const wchar_t* class_path)
{
    auto* cls = find_object_as<UClass>(class_path);
    return tree && cls ? UObjectGlobals::NewObject<UObject>(tree, cls) : nullptr;
}

template <class T> bool call_with(UObject* obj, const wchar_t* fn, std::string_view param, T value)
{
    FunctionCall call(obj, fn);
    return call.set(param, value) && call.invoke();
}

UObject* add_to_row(UObject* row, UObject* widget)
{
    FunctionCall add(row, STR("AddChildToHorizontalBox"));
    add.set("Content", widget);
    return add.invoke() ? add.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

std::string slate_color(Linear c)
{
    return std::format("(SpecifiedColor=(R={:.6f},G={:.6f},B={:.6f},A={:.6f}),ColorUseRule=UseColor_Specified)", c.r,
                       c.g, c.b, c.a);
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

UObject* make_text_box(UObject* tree, UObject* template_button, const wchar_t* hint, float width)
{
    // Owned by the menu's WidgetTree like its own widgets; the box slot keeps it alive until the menu goes.
    UObject* text_box = make_widget(tree, STR("/Script/UMG.EditableTextBox"));
    if (!text_box)
    {
        return nullptr;
    }
    if (auto* min_width = text_box->GetValuePtrByPropertyNameInChain<float>(STR("MinimumDesiredWidth")))
    {
        *min_width = width;
    }
    set_hint(text_box, hint);
    style_code_box(text_box, template_button);
    return text_box;
}

UObject* make_menu_text(UObject* tree, UObject* template_button, MenuText kind)
{
    constexpr float k_wrap_at = 620.f;
    UObject* text = make_widget(tree, STR("/Script/UMG.TextBlock"));
    UObject* label = template_button ? field_object(template_button, STR("ButtonText")) : nullptr;
    if (!text || !label)
    {
        return nullptr;
    }
    if (const auto font = read_text(label, "Font"))
    {
        const int size = font_size(*font);
        write_text(text, "Font", kind == MenuText::Detail && size > 0 ? with_font_size(*font, size * 2 / 3) : *font);
    }
    const auto highlight = read_text(template_button, "MainButtonHighlightColor");
    if (kind == MenuText::Title && highlight)
    {
        write_text(text, "ColorAndOpacity",
                   std::format("(SpecifiedColor={},ColorUseRule=UseColor_Specified)", *highlight));
    }
    else
    {
        write_text(text, "ColorAndOpacity", slate_color(linear(k_text)));
    }
    write_text(text, "AutoWrapText", "True");
    write_text(text, "WrapTextAt", std::format("{:.6f}", k_wrap_at));
    set_visible(text, false);
    return text;
}

StatusLine make_status_line(UObject* tree, UObject* template_button)
{
    UObject* panel = make_widget(tree, STR("/Script/UMG.Border"));
    UObject* row = make_widget(tree, STR("/Script/UMG.HorizontalBox"));
    UObject* accent = make_widget(tree, STR("/Script/UMG.Image"));
    UObject* text = make_widget(tree, STR("/Script/UMG.TextBlock"));
    if (!panel || !row || !accent || !text)
    {
        return {};
    }
    const Linear back = linear(k_panel);
    write_text(panel, "Background", fill(back.r, back.g, back.b, back.a));
    // The border copies its padding to its content's slot, so this goes before SetContent.
    write_text(panel, "Padding", "(Left=0.000000,Top=0.000000,Right=0.000000,Bottom=0.000000)");
    write_text(accent, "Brush",
               std::format("(ImageSize=(X={0:.6f},Y={0:.6f}),{1}", k_accent_width, fill(1.f, 1.f, 1.f, 1.f).substr(1)));

    UObject* label = template_button ? field_object(template_button, STR("ButtonText")) : nullptr;
    if (const auto font = read_text(label, "Font"))
    {
        const int size = font_size(*font);
        write_text(text, "Font", size > 0 ? with_font_size(*font, size * 3 / 4) : *font);
    }
    write_text(text, "ColorAndOpacity", slate_color(linear(k_text)));
    write_text(text, "AutoWrapText", "True"); // a bitfield, which import text handles

    UObject* text_slot = nullptr;
    if (!call_with(panel, STR("SetContent"), "Content", row) || !add_to_row(row, accent) ||
        !(text_slot = add_to_row(row, text)))
    {
        return {};
    }
    call_with(text_slot, STR("SetSize"), "InSize", ChildSize{1.f, 1, {}}); // fill, so long text wraps
    call_with(text_slot, STR("SetPadding"), "InPadding", k_text_padding);
    call_with(text_slot, STR("SetVerticalAlignment"), "InVerticalAlignment", k_v_align_center);
    set_visible(panel, false);
    return {FWeakObjectPtr(panel), FWeakObjectPtr(accent), FWeakObjectPtr(text)};
}

void set_status_text(const StatusLine& line, std::string_view text, core::ToastKind kind)
{
    if (UObject* label = line.text.Get())
    {
        set_text(label, platform::utf8_to_wide(text));
    }
    if (UObject* accent = line.accent.Get())
    {
        call_with(accent, STR("SetColorAndOpacity"), "InColorAndOpacity", linear(toast_color(kind)));
    }
    set_visible(line.panel.Get(), !text.empty());
}

} // namespace gsscoop::game
