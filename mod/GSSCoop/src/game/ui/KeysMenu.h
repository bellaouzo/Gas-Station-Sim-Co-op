#pragma once
// The Co-op keys screen behind the main menu's button of that name: one row per co-op key with its key,
// a click on a row waits for the new key, and Reset to defaults. Drawn in the menu's own button column with
// the game's MainButton widgets, like WorldsMenu, while MainMenuButtons hides the game's buttons.
// Game thread only.
#include "platform/KeyBinds.h"

#include <array>
#include <cstdint>
#include <optional>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class CoopKeys;

class KeysMenu
{
  public:
    explicit KeysMenu(CoopKeys& keys) : m_keys(keys) {}

    // Makes its widgets, collapsed, at the end of the overview's button box and adds them to added.
    bool build(RC::Unreal::UObject* overview, std::vector<RC::Unreal::UObject*>& added);
    void forget();
    // True when button is one of ours; the press is handled at the next tick.
    bool on_button_event(RC::Unreal::UObject* button);
    void open();
    void close();
    bool is_open() const { return m_open; }
    // True once Back closed the screen.
    bool tick(double now);

  private:
    enum Button
    {
        Reset,
        Back,
        ButtonCount,
    };

    void press(Button button, double now);
    void refresh();
    void rebuild_navigation();
    void focus();

    CoopKeys& m_keys;
    RC::Unreal::FWeakObjectPtr m_overview;
    RC::Unreal::FWeakObjectPtr m_title;
    RC::Unreal::FWeakObjectPtr m_note;
    std::array<RC::Unreal::FWeakObjectPtr, platform::k_key_action_count> m_rows;
    std::array<RC::Unreal::FWeakObjectPtr, platform::k_key_action_count> m_details;
    std::array<RC::Unreal::FWeakObjectPtr, ButtonCount> m_buttons;
    bool m_open{};
    std::uint32_t m_shown{};
    std::uint32_t m_opened_at{}; // the keys' version when the screen opened: the note starts as the hint
    bool m_was_capturing{};      // at the end of the last tick
    std::optional<Button> m_pressed;
    std::optional<int> m_pressed_row;
    int m_focus_row{-1}; // -1: the first row
    bool m_focus_pending{};
};

} // namespace gsscoop::game
