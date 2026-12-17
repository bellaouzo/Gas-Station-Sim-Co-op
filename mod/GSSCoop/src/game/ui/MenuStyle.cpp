#include "MenuStyle.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "hud/HudStyle.h"
#include "MenuStyleParts.h"
#include "MenuWidgets.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cwctype>
#include <format>
#include <optional>
#include <string>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Prop<Linear> k_highlight{L"MainButtonHighlightColor"}; // MainButton_C
const Prop<bool> k_only_uppercase{L"OnlyUppercase"};         // GlobalInteractableUserWidget_C
const Prop<float> k_min_width{L"MinimumDesiredWidth"};       // UEditableTextBox

// Our screens' text column. Titles keep it this wide, and notes and help lines wrap to it.
constexpr float k_column_width = 600.f;
constexpr float k_detail_indent = 24.f;
constexpr float k_detail_gap = 12.f; // under a help line, before the next row
constexpr float k_note_gap = 14.f;
constexpr int k_note_percent = 65; // of the buttons' font size
constexpr int k_detail_percent = 55;
constexpr float k_note_whiten = 0.6f;
constexpr std::uint8_t k_to_upper = 2; // ETextTransformPolicy

int scaled(int size, int percent)
{
    return std::max(12, (size * percent + 50) / 100);
}

Linear highlight_of(UObject* template_button)
{
    return k_highlight.get(template_button).value_or(linear(k_orange));
}

Linear toward_white(Linear c, float t)
{
    return {c.r + (1.f - c.r) * t, c.g + (1.f - c.g) * t, c.b + (1.f - c.b) * t, 1.f};
}

UObject* make_menu_text(UObject* tree, UObject* template_button, MenuText kind)
{
    UObject* text = make_widget(tree, STR("/Script/UMG.TextBlock"));
    UObject* label = template_button ? field_object(template_button, STR("ButtonText")) : nullptr;
    if (!text || !label)
    {
        return nullptr;
    }
    if (const auto font = read_text(label, "Font"))
    {
        const int size = font_size(*font);
        const int percent = kind == MenuText::Note ? k_note_percent : k_detail_percent;
        write_text(text, "Font",
                   kind == MenuText::Title || size <= 0 ? *font : with_font_size(*font, scaled(size, percent)));
    }
    const Linear highlight = highlight_of(template_button);
    const Linear color = kind == MenuText::Title  ? highlight
                         : kind == MenuText::Note ? toward_white(highlight, k_note_whiten)
                                                  : linear(k_text_2);
    write_text(text, "ColorAndOpacity", slate_color(color));
    write_text(text, "AutoWrapText", "True");
    const float wrap = kind == MenuText::Detail ? k_column_width - k_detail_indent : k_column_width;
    write_text(text, "WrapTextAt", std::format("{:.6f}", wrap));
    set_shadow(text, kind == MenuText::Title ? 2.f : 1.f);
    if (kind == MenuText::Title)
    {
        call_with(text, STR("SetMinDesiredWidth"), "InMinDesiredWidth", k_column_width);
        if (menu_uses_caps(template_button))
        {
            call_with(text, STR("SetTextTransformPolicy"), "InTransformPolicy", k_to_upper);
        }
    }
    set_visible(text, false);
    return text;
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

UObject* make_widget(UObject* tree, const wchar_t* class_path)
{
    auto* cls = find_object_as<UClass>(class_path);
    return tree && cls ? UObjectGlobals::NewObject<UObject>(tree, cls) : nullptr;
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
    k_min_width.set(text_box, width);
    set_hint(text_box, hint);
    style_code_box(text_box, template_button);
    return text_box;
}

void style_hud_text_box(UObject* text_box, int font_size)
{
    const auto font = read_text(text_box, "Font");
    const Linear panel = linear(k_panel);
    const std::string brush = fill(panel.r, panel.g, panel.b, panel.a);
    constexpr const char* k_white = "(SpecifiedColor=(R=1.000000,G=1.000000,B=1.000000,A=1.000000),"
                                    "ColorUseRule=UseColor_Specified)";
    std::string style = std::format("(BackgroundImageNormal={0},BackgroundImageHovered={0},BackgroundImageFocused={0},"
                                    "Padding=(Left=12.000000,Top=6.000000,Right=12.000000,Bottom=6.000000),"
                                    "ForegroundColor={1},BackgroundColor={1}",
                                    brush, k_white);
    style += font ? ",Font=" + with_font_size(*font, font_size) + ")" : std::string(")");
    if (!write_text(text_box, "WidgetStyle", style))
    {
        log_warn("chat", "could not restyle the chat box; it keeps the engine's look");
    }
    if (font)
    {
        write_text(text_box, "Font", with_font_size(*font, font_size));
    }
    write_text(text_box, "ForegroundColor", "(R=1.000000,G=1.000000,B=1.000000,A=1.000000)");
}

UObject* add_menu_text(UObject* tree, UObject* box, UObject* template_button, MenuText kind)
{
    UObject* text = box ? make_menu_text(tree, template_button, kind) : nullptr;
    UObject* slot = text ? add_to_menu_box(box, text, nullptr) : nullptr;
    if (!slot)
    {
        return nullptr;
    }
    const std::array<float, 4> padding = slot_padding(template_button);
    const auto [left, top, right, bottom] = padding;
    switch (kind)
    {
    case MenuText::Title:
        set_slot_padding(slot, {left, top + 4.f, right, 2.f});
        break;
    case MenuText::Note:
        set_slot_padding(slot, {left, 2.f, right, k_note_gap});
        break;
    case MenuText::Detail:
        set_slot_padding(slot, {left + k_detail_indent, 0.f, right, bottom + k_detail_gap});
        break;
    }
    return text;
}

void style_button_label(UObject* button, UObject* template_button)
{
    UObject* label = button ? field_object(button, STR("ButtonText")) : nullptr;
    if (!label)
    {
        return;
    }
    set_shadow(label, 2.f);
    // The game's buttons are upper-cased once, when they are built, so labels set later need the policy.
    if (menu_uses_caps(template_button))
    {
        call_with(label, STR("SetTextTransformPolicy"), "InTransformPolicy", k_to_upper);
    }
}

bool menu_uses_caps(UObject* template_button)
{
    static FWeakObjectPtr s_checked;
    static bool s_caps{};
    if (!template_button)
    {
        return false;
    }
    if (s_checked.Get() == template_button)
    {
        return s_caps;
    }
    // The label shows the setting once the button is built. The widget's own copy of the flag is the fallback.
    UObject* label = field_object(template_button, STR("ButtonText"));
    bool letters = false;
    bool lower = false;
    for (const wchar_t c : label ? text_box_text(label) : std::wstring())
    {
        letters = letters || std::iswalpha(c);
        lower = lower || std::iswlower(c);
    }
    s_caps = letters ? !lower : k_only_uppercase.get(template_button).value_or(false);
    s_checked = FWeakObjectPtr(template_button);
    return s_caps;
}

std::string describe_menu_style(UObject* template_button)
{
    UObject* label = template_button ? field_object(template_button, STR("ButtonText")) : nullptr;
    const auto font = read_text(label, "Font");
    const int size = font ? font_size(*font) : 0;
    return std::format("labels in {}, text sizes {} (buttons, titles), {} (notes), {} (help)",
                       menu_uses_caps(template_button) ? "capitals" : "mixed case", size, scaled(size, k_note_percent),
                       scaled(size, k_detail_percent));
}

} // namespace gsscoop::game
