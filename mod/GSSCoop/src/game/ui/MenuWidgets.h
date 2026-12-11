#pragma once
// Small UMG helpers for widgets the mod adds to the game's menus, called through reflection.
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

void remove_from_parent(RC::Unreal::UObject* widget);
// Moves `ours` (already added at the end of `box`) to just after `anchor`, keeping every other child's layout.
void place_after(RC::Unreal::UObject* box, RC::Unreal::UObject* anchor, const std::vector<RC::Unreal::UObject*>& ours);
// Sets a MainButton's label, both the field its PreConstruct reads and the TextBlock it shows.
void set_label(RC::Unreal::UObject* button, const wchar_t* label);
// Sets a TextBlock's text.
void set_text(RC::Unreal::UObject* text_block, const std::wstring& text);
// Sets an EditableTextBox's hint, shown while it is empty.
void set_hint(RC::Unreal::UObject* text_box, const wchar_t* hint);
void set_visible(RC::Unreal::UObject* widget, bool visible);
void set_keyboard_focus(RC::Unreal::UObject* widget);
// GSSBaseWidget:ShowMessageOnScreen, the game's own alert ("not enough money"), shown for `seconds`.
bool show_game_message(RC::Unreal::UObject* widget, const std::wstring& text, float seconds);
// An EditableTextBox's current text. Leaks one engine string per call, so call it on a button press only.
std::string text_box_string(RC::Unreal::UObject* text_box);

} // namespace gsscoop::game
