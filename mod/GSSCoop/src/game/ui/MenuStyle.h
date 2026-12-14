#pragma once
// Makes the widgets the mod adds to the main menu look like the menu's own MainButtons, by copying the
// template button's font and colours through export text, and keeps them readable over the bright menu map.
// Anything missing keeps the engine's default look.
#include "core/UiState.h"

#include <string>
#include <string_view>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

void style_code_box(RC::Unreal::UObject* text_box, RC::Unreal::UObject* template_button);
// A text box in tree styled like style_code_box, with a hint and a minimum width; null if it can't be made.
RC::Unreal::UObject* make_text_box(RC::Unreal::UObject* tree, RC::Unreal::UObject* template_button, const wchar_t* hint,
                                   float width);
// A text box drawn like the HUD's panels: their dark fill and white text in its own font at font_size.
void style_hud_text_box(RC::Unreal::UObject* text_box, int font_size);
// A new widget of the class (a /Script/UMG path) owned by tree; null if it can't be made.
RC::Unreal::UObject* make_widget(RC::Unreal::UObject* tree, const wchar_t* class_path);

enum class MenuText
{
    Title,  // the buttons' font and casing in their highlight colour
    Note,   // a status line under the title, smaller, in a pale tint of the highlight
    Detail, // a help line under a row: smaller again, light grey, indented
};

// A TextBlock in tree for a page of the menu, added at the end of box with the spacing for its kind and
// collapsed; null if it can't be made. Every kind has a drop shadow so it reads on the bright menu map.
RC::Unreal::UObject* add_menu_text(RC::Unreal::UObject* tree, RC::Unreal::UObject* box,
                                   RC::Unreal::UObject* template_button, MenuText kind);
// Gives one of our MainButtons the shadow of our texts and the casing of the menu's own buttons.
void style_button_label(RC::Unreal::UObject* button, RC::Unreal::UObject* template_button);
// True when the menu's own buttons show their labels in capitals (MenuSystemPro's OnlyUppercase setting).
bool menu_uses_caps(RC::Unreal::UObject* template_button);
// The text sizes and casing in use, for the log.
std::string describe_menu_style(RC::Unreal::UObject* template_button);

// A dark panel behind the menu's button column while a co-op screen is open. The column is wrapped once in
// two Borders: a frame that takes over its slot and the panel inside it. Shown, the frame packs the panel to
// the top left of the column's area so it is only as big as what is open; hidden, both are see-through and
// fill the area, so the game's own menu lays out as before.
struct Backdrop
{
    RC::Unreal::FWeakObjectPtr panel;
    RC::Unreal::FWeakObjectPtr panel_in_frame; // the frame's content slot
    RC::Unreal::FWeakObjectPtr column_in_panel;
};

// Wraps column (hidden); empty if it can't, and the column stays as it was.
Backdrop make_backdrop(RC::Unreal::UObject* tree, RC::Unreal::UObject* column);
void show_backdrop(const Backdrop& backdrop, bool shown);

// The menu's status line, drawn like the HUD's toasts: a dark panel with an accent bar in the kind's colour.
struct StatusLine
{
    RC::Unreal::FWeakObjectPtr panel; // the widget that goes in the menu's button box
    RC::Unreal::FWeakObjectPtr accent;
    RC::Unreal::FWeakObjectPtr text;
};

// Builds the widgets in the menu's WidgetTree, collapsed. The panel is null if any of them can't be made.
StatusLine make_status_line(RC::Unreal::UObject* tree, RC::Unreal::UObject* template_button);
// Shows the text with the accent for its kind, or collapses the line when the text is empty.
void set_status_text(const StatusLine& line, std::string_view text, core::ToastKind kind);

// An FSlateFontInfo's export text with its Size changed (OutlineSize is left alone).
std::string with_font_size(std::string_view font_text, int size);

} // namespace gsscoop::game
