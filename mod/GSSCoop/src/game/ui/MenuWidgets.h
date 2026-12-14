#pragma once
// Small UMG helpers for widgets the mod adds to the game's menus, called through reflection.
#include <array>
#include <cstdint>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

void remove_from_parent(RC::Unreal::UObject* widget);
// Adds widget at the end of a VerticalBox with the padding of spacing_from's slot. Returns the new slot.
RC::Unreal::UObject* add_to_menu_box(RC::Unreal::UObject* box, RC::Unreal::UObject* widget,
                                     RC::Unreal::UObject* spacing_from);
// A new MainButton like the overview's LoadGameButton, labelled and added at the end of its button box.
RC::Unreal::UObject* make_menu_button(RC::Unreal::UObject* overview, const wchar_t* label);
// Moves `ours` (already added at the end of `box`) to just after `anchor`, keeping every other child's layout.
void place_after(RC::Unreal::UObject* box, RC::Unreal::UObject* anchor, const std::vector<RC::Unreal::UObject*>& ours);
// Moves content into holder (a content widget such as a Border) and puts top, which already holds holder, where
// content was in its parent, with content's slot layout. False, with content back in place, if it can't.
bool wrap_in_place(RC::Unreal::UObject* content, RC::Unreal::UObject* holder, RC::Unreal::UObject* top);
// The padding of widget's slot, zero if it has none.
std::array<float, 4> slot_padding(RC::Unreal::UObject* widget);
void set_slot_padding(RC::Unreal::UObject* slot, const std::array<float, 4>& padding);
// Sets a MainButton's label, both the field its PreConstruct reads and the TextBlock it shows.
void set_label(RC::Unreal::UObject* button, const wchar_t* label);
// Sets a TextBlock's text.
void set_text(RC::Unreal::UObject* text_block, const std::wstring& text);
// Sets a TextBlock's text from UTF-8, and collapses it while the text is empty.
void show_text(RC::Unreal::UObject* text_block, const std::string& text);
// Sets an EditableTextBox's hint, shown while it is empty.
void set_hint(RC::Unreal::UObject* text_box, const wchar_t* hint);
void set_visible(RC::Unreal::UObject* widget, bool visible);
void set_keyboard_focus(RC::Unreal::UObject* widget);
// GSSBaseWidget:ShowMessageOnScreen, the game's own alert ("not enough money"), shown for `seconds`.
bool show_game_message(RC::Unreal::UObject* widget, const std::wstring& text, float seconds);
// The current text of an EditableTextBox or a TextBlock. Leaks one engine string per call, so call it rarely.
std::wstring text_box_text(RC::Unreal::UObject* text_box);
// The same, ASCII only (anything else becomes '?').
std::string text_box_string(RC::Unreal::UObject* text_box);

// A widget collapsed by hide_others, with the visibility it had.
struct HiddenWidget
{
    RC::Unreal::FWeakObjectPtr widget;
    std::uint8_t visibility{};
};

// Collapses every child of box that is not in keep and was not collapsed already.
std::vector<HiddenWidget> hide_others(RC::Unreal::UObject* box, const std::vector<RC::Unreal::UObject*>& keep);
// Gives each its visibility back.
void unhide(const std::vector<HiddenWidget>& hidden);

} // namespace gsscoop::game
