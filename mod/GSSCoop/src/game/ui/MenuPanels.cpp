// MenuStyle's panels: the backdrop behind the co-op screens and the status line.
#include "common/Platform.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "hud/HudStyle.h"
#include "MenuStyle.h"
#include "MenuStyleParts.h"
#include "MenuWidgets.h"

#include <array>
#include <cstdint>
#include <format>
#include <string>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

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

constexpr Color k_menu_panel = hex(0x141417A6); // the HUD's panel colour at 65 percent
constexpr std::array<float, 4> k_panel_padding{28.f, 20.f, 28.f, 24.f};
constexpr std::uint8_t k_self_hit_test_invisible = 4; // ESlateVisibility
constexpr std::uint8_t k_align_fill = 0;              // EHorizontalAlignment, EVerticalAlignment
constexpr std::uint8_t k_align_start = 1;             // HAlign_Left, VAlign_Top

UObject* add_to_row(UObject* row, UObject* widget)
{
    FunctionCall add(row, STR("AddChildToHorizontalBox"));
    add.set("Content", widget);
    return add.invoke() ? add.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

} // namespace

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
