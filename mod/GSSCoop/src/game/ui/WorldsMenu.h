#pragma once
// The co-op screen behind the main menu's Host co-op button: the host's co-op worlds (newest played first)
// with New world, Host, Rename and Delete. It is drawn in the menu's own button column with the game's
// MainButton widgets and font, while MainMenuButtons hides the game's buttons. Game thread only.
#include "core/session/CoopWorld.h"

#include <array>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class WorldsMenu
{
  public:
    enum class Action
    {
        None,
        Host,      // id: the world; invite Steam friends
        HostCode,  // id: the world; host with a room code
        NewGame,   // a new world from a new game
        WantSaves, // the import page needs show_saves
        Import,    // id: the save's slot
        Rename,    // id: the world, text: the typed name
        Delete,    // id: the world
        Close,
    };

    struct Choice
    {
        Action action{Action::None};
        std::string id;
        std::string text;
    };

    // Makes its widgets, collapsed, at the end of the overview's button box and adds them to added.
    bool build(RC::Unreal::UObject* overview, std::vector<RC::Unreal::UObject*>& added);
    void forget();
    // True when button is one of ours; the press is handled at the next tick.
    bool on_button_event(RC::Unreal::UObject* button);
    // Shows the list, or the page of the world select names; note is a line of feedback.
    void open(std::vector<core::MenuRow> worlds, const std::string& select, const std::string& note);
    void show_saves(std::vector<core::MenuRow> saves);
    void close();
    bool is_open() const { return m_page != Page::Closed; }
    Choice tick();

  private:
    enum class Page
    {
        Closed,
        List,
        World,
        New,
        Import,
        Rename,
        Delete,
    };

    enum Button
    {
        More,
        NewWorld,
        HostInvite,
        HostCode,
        Rename,
        Delete,
        StartNewGame,
        ImportSave,
        SaveName,
        ConfirmDelete,
        Back,
        ButtonCount,
    };

    static constexpr int k_rows = 5;

    void show(Page page);
    void show_rows(const std::vector<core::MenuRow>& rows);
    void set_note(const std::string& text);
    void press(Button button);
    void press_row(int row);
    const std::vector<core::MenuRow>& listed() const;
    const core::MenuRow* selected() const;
    void rebuild_navigation();
    void focus();

    RC::Unreal::FWeakObjectPtr m_overview;
    RC::Unreal::FWeakObjectPtr m_title;
    RC::Unreal::FWeakObjectPtr m_note;
    RC::Unreal::FWeakObjectPtr m_name_box;
    std::array<RC::Unreal::FWeakObjectPtr, k_rows> m_rows;
    std::array<RC::Unreal::FWeakObjectPtr, k_rows> m_details;
    std::array<RC::Unreal::FWeakObjectPtr, ButtonCount> m_buttons;
    std::vector<core::MenuRow> m_worlds;
    std::vector<core::MenuRow> m_saves;
    Page m_page{Page::Closed};
    std::size_t m_first{}; // the first row shown
    std::string m_selected;
    std::string m_feedback; // shown once on the next page
    std::optional<Button> m_pressed;
    std::optional<int> m_pressed_row;
    bool m_focus_pending{}; // the Slate widgets exist one tick after they are shown
    Choice m_choice;
};

} // namespace gsscoop::game
