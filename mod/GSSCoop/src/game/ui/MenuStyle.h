#pragma once
// Makes the widgets the mod adds to the main menu look like the menu's own MainButtons, by copying the
// template button's font and colours through export text. Anything missing keeps the engine's default look.
#include "core/UiState.h"

#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

void style_code_box(RC::Unreal::UObject* text_box, RC::Unreal::UObject* template_button);
void style_status_label(RC::Unreal::UObject* label, RC::Unreal::UObject* template_button);
// Shows the text in the label, coloured for its kind, or collapses it when empty.
void set_status_text(RC::Unreal::UObject* label, std::string_view text, core::ToastKind kind);

// An FSlateFontInfo's export text with its Size changed (OutlineSize is left alone).
std::string with_font_size(std::string_view font_text, int size);

} // namespace gsscoop::game
