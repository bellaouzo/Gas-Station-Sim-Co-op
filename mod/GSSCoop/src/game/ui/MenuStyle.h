#pragma once
// Makes the widgets the mod adds to the main menu look like the menu's own MainButtons, by copying the
// template button's font and colours through export text. Anything missing keeps the engine's default look.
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

enum class MenuText
{
    Title,  // the buttons' font in their highlight colour
    Detail, // smaller, in the HUD's text colour, wrapping
};

// A TextBlock in tree for a page of the menu; null if it can't be made.
RC::Unreal::UObject* make_menu_text(RC::Unreal::UObject* tree, RC::Unreal::UObject* template_button, MenuText kind);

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
