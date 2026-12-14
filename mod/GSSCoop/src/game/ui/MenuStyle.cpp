#include "MenuStyle.h"

#include "common/Platform.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/PropertyText.h"
#include "game/engine/ReplicaSpawn.h"
#include "hud/HudStyle.h"
#include "MenuWidgets.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cwctype>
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

// Our screens' text column. Titles keep it this wide, and notes and help lines wrap to it.
constexpr float k_column_width = 600.f;
constexpr float k_detail_indent = 24.f;
constexpr float k_detail_gap = 12.f; // under a help line, before the next row
constexpr float k_note_gap = 14.f;
constexpr int k_note_percent = 65; // of the buttons' font size
constexpr int k_detail_percent = 55;
constexpr float k_note_whiten = 0.6f;
constexpr Color k_menu_panel = hex(0x141417A6); // the HUD's panel colour at 65 percent
constexpr std::array<float, 4> k_panel_padding{28.f, 20.f, 28.f, 24.f};
constexpr Linear k_shadow{0.f, 0.f, 0.f, 0.8f};
constexpr std::uint8_t k_self_hit_test_invisible = 4; // ESlateVisibility
constexpr std::uint8_t k_to_upper = 2;                // ETextTransformPolicy
constexpr std::uint8_t k_align_fill = 0;              // EHorizontalAlignment, EVerticalAlignment
constexpr std::uint8_t k_align_start = 1;             // HAlign_Left, VAlign_Top

int scaled(int size, int percent)
{
    return std::max(12, (size * percent + 50) / 100);
}

Linear highlight_of(UObject* template_button)
{
    const auto* c = template_button
                        ? template_button->GetValuePtrByPropertyNameInChain<Linear>(STR("MainButtonHighlightColor"))
                        : nullptr;
    return c ? *c : linear(k_orange);
}

Linear toward_white(Linear c, float t)
{
    return {c.r + (1.f - c.r) * t, c.g + (1.f - c.g) * t, c.b + (1.f - c.b) * t, 1.f};
}

void set_shadow(UObject* text, float offset)
{
    call_with(text, STR("SetShadowOffset"), "InShadowOffset", std::array<float, 2>{offset, offset});
    call_with(text, STR("SetShadowColorAndOpacity"), "InShadowColorAndOpacity", k_shadow);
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
    if (auto* min_width = text_box->GetValuePtrByPropertyNameInChain<float>(STR("MinimumDesiredWidth")))
    {
        *min_width = width;
    }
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
    const auto [left, top, right, bottom] = slot_padding(template_button);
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
    const bool* flag = template_button->GetValuePtrByPropertyNameInChain<bool>(STR("OnlyUppercase"));
    s_caps = letters ? !lower : flag && *flag;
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

Backdrop make_backdrop(UObject* tree, UObject* column)
{
    UObject* frame = make_widget(tree, STR("/Script/UMG.Border"));
    UObject* panel = make_widget(tree, STR("/Script/UMG.Border"));
    if (!frame || !panel || !column)
    {
        return {};
    }
    write_text(frame, "Background", "(DrawAs=NoDrawType)");
    write_text(panel, "Background", fill(1.f, 1.f, 1.f, 1.f));
    write_text(panel, "BrushColor", "(R=0.000000,G=0.000000,B=0.000000,A=0.000000)");
    for (UObject* border : {frame, panel})
    {
        // The border copies its padding to its content's slot, so this goes before SetContent.
        write_text(border, "Padding", "(Left=0.000000,Top=0.000000,Right=0.000000,Bottom=0.000000)");
        call_with(border, STR("SetVisibility"), "InVisibility", k_self_hit_test_invisible);
    }
    FunctionCall hold(frame, STR("SetContent"));
    UObject* panel_slot =
        hold.set("Content", panel) && hold.invoke() ? hold.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    if (!panel_slot || !wrap_in_place(column, panel, frame))
    {
        return {};
    }
    FunctionCall content(panel, STR("GetContentSlot"));
    UObject* column_slot = content.invoke() ? content.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    FunctionCall parent(frame, STR("GetParent"));
    UObject* area = parent.invoke() ? parent.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    log_info("menu", std::format("co-op screens: a dark panel behind the button column (which sits in a {})",
                                 area ? narrow(area->GetClassPrivate()->GetName()) : std::string("?")));
    return {FWeakObjectPtr(panel), FWeakObjectPtr(panel_slot), FWeakObjectPtr(column_slot)};
}

void show_backdrop(const Backdrop& backdrop, bool shown)
{
    if (UObject* slot = backdrop.panel_in_frame.Get())
    {
        const std::uint8_t align = shown ? k_align_start : k_align_fill;
        call_with(slot, STR("SetHorizontalAlignment"), "InHorizontalAlignment", align);
        call_with(slot, STR("SetVerticalAlignment"), "InVerticalAlignment", align);
    }
    if (UObject* slot = backdrop.column_in_panel.Get())
    {
        call_with(slot, STR("SetPadding"), "InPadding", shown ? k_panel_padding : std::array<float, 4>{});
    }
    if (UObject* panel = backdrop.panel.Get())
    {
        call_with(panel, STR("SetBrushColor"), "InBrushColor", shown ? linear(k_menu_panel) : Linear{});
    }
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
    set_shadow(text, 1.f);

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
