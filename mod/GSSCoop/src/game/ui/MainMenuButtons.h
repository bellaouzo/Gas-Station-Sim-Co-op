#pragma once
// Adds "Host co-op", "Join co-op", "Co-op keys" and "Co-op look" to the game's main menu. Host co-op opens the co-op
// worlds screen (WorldsMenu); Join co-op opens a choice in the same list: Steam friend or room code, and a text box for
// the code. Co-op keys opens the keys screen (KeysMenu), and Co-op look the colour and character (LookMenu). While any
// of these is open the game's own buttons are collapsed and a dark panel sits behind the column. Below them a status
// line shows a join in progress or the last problem, since the HUD isn't drawn here, and under it an update button
// while a newer GSSCoop can be installed, and the GSSCoop version sits in the corner (VersionLabel). They are rebuilt
// every time the menu is, since they die with the menu map.
// Game thread only.
#include "core/Every.h"
#include "core/session/CoopWorld.h"
#include "core/UiState.h"
#include "KeysMenu.h"
#include "LookMenu.h"
#include "MenuStyle.h"
#include "MenuWidgets.h"
#include "VersionLabel.h"
#include "WorldsMenu.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class CoopKeys;
class HookRegistry;

class MainMenuButtons
{
  public:
    MainMenuButtons(CoopKeys& keys, platform::Config& config) : m_keys(keys), m_keys_menu(keys), m_look_menu(config) {}

    enum class Click
    {
        None,
        OpenWorlds,    // Host co-op: the screen needs show_worlds
        HostLatest,    // Host co-op without the worlds screen (it could not be built): the latest save
        HostWorld,     // invite Steam friends to world
        HostWorldCode, // host world with a room code
        NewWorld,      // a new world from a new game
        WantSaves,     // the screen needs show_saves
        ImportSave,    // a new world from the save in text
        RenameWorld,   // text is the typed name
        DeleteWorld,
        JoinFriend,
        JoinCode,
        Cancel, // stop the join that is running
        Update, // install the GSSCoop release on offer
    };

    struct Choice
    {
        Click click{Click::None};
        std::string code;  // JoinCode only
        std::string world; // the world's id
        std::string text;  // ImportSave: the slot; RenameWorld: the name
    };

    void install(HookRegistry& hooks);
    // call only while the menu map is loaded; returns a choice made since the last tick
    Choice tick(double now);
    // every tick; while it is busy only the status and Cancel are shown
    void set_status(core::UiState::MenuLine line) { m_status = std::move(line); }
    // The update button's label below the status line; empty hides it.
    void set_update(std::string label);
    // The version label on the main and pause menus (core::version_line).
    void set_version(std::string text) { m_version.set_text(std::move(text)); }
    void forget();
    // Opens the co-op worlds screen on its list, or on the world select names, with a line of feedback.
    void show_worlds(std::vector<core::MenuRow> worlds, const std::string& select = {}, const std::string& note = {});
    // The saves a new world can start from, for the screen's import page.
    void show_saves(std::vector<core::MenuRow> saves) { m_worlds.show_saves(std::move(saves)); }
    // Runs the menu's own Continue, which loads the latest save with its loading screen and DLC check.
    // False until the menu has a save to continue; callers try again on a later tick.
    bool continue_latest_save();
    // Runs the menu's own New Game button: its confirm dialog when there are saves, then the map choice.
    bool open_new_game();
    // Starts a new game on map right away, as picking it in the map choice does. map is a short name
    // ("DemoMapka") or a package path.
    bool start_new_game(std::string_view map);
    // The player picked a map for a new game since the last call (not through start_new_game).
    bool take_map_picked() { return std::exchange(m_map_picked, false); }

  private:
    enum class Page
    {
        Main,
        Worlds,
        Join,
        Code,
        Keys,
        Look,
        Busy,
    };

    enum Item
    {
        HostMenu,
        JoinMenu,
        OpenKeys,
        OpenLook,
        JoinFriend,
        JoinCode,
        CodeOk,
        Back,
        CancelJoin,
        UpdateMod,
        ItemCount,
    };

    bool attach(RC::Unreal::UObject* overview);
    RC::Unreal::UObject* add_code_box(RC::Unreal::UObject* overview);
    RC::Unreal::UObject* add_status_line(RC::Unreal::UObject* overview);
    void apply_status();
    void on_button_event(RC::Unreal::UObject* button);
    void press(Item item);
    void take_worlds_choice();
    void show(Page page);
    void rebuild_navigation();
    void hide_game_buttons(bool hide);
    void show_panel(bool shown);
    void focus_page();
    std::string typed_code();

    RC::Unreal::FWeakObjectPtr m_overview;
    std::array<RC::Unreal::FWeakObjectPtr, ItemCount> m_items;
    RC::Unreal::FWeakObjectPtr m_code_box;
    RC::Unreal::FWeakObjectPtr m_join_title;
    Backdrop m_backdrop;
    bool m_backdrop_tried{}; // made the first time a co-op page opens, when we set the focus anyway
    WorldsMenu m_worlds;
    bool m_worlds_built{};
    CoopKeys& m_keys;
    KeysMenu m_keys_menu;
    bool m_keys_built{};
    LookMenu m_look_menu;
    bool m_look_built{};
    std::vector<RC::Unreal::FWeakObjectPtr> m_ours; // every widget the mod added to the menu
    std::vector<HiddenWidget> m_hidden;
    StatusLine m_status_line;
    core::UiState::MenuLine m_status;
    core::UiState::MenuLine m_shown; // what the status line shows now
    std::string m_update_label;
    VersionLabel m_version;
    Page m_page{Page::Main};
    std::optional<Item> m_pressed;
    bool m_focus_pending{};
    Choice m_choice;
    bool m_failed{};
    int m_attempts{};
    bool m_continue_missing_logged{};
    bool m_map_picked{};
    bool m_starting_new_game{}; // start_new_game is calling OnMapSelected
    core::Every m_search{1.0};  // for the main menu while it isn't found
};

} // namespace gsscoop::game
