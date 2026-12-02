#pragma once
// Adds "Host co-op" and "Join co-op" to the game's main menu. Each opens a choice in the same list:
// Steam invite or room code to host, Steam friend or room code to join, and a text box for the code.
// They are rebuilt every time the menu is, since they die with the menu map. Game thread only.
#include <Unreal/FWeakObjectPtr.hpp>

#include <array>
#include <optional>
#include <string>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookRegistry;

class MainMenuButtons
{
  public:
    enum class Click
    {
        None,
        HostInvite,
        HostCode,
        JoinFriend,
        JoinCode,
    };

    struct Choice
    {
        Click click{Click::None};
        std::string code;  // JoinCode only
    };

    void install(HookRegistry& hooks);
    // call only while the menu map is loaded; returns a choice made since the last tick
    Choice tick(double now);
    void forget();
    // Runs the menu's own Continue, which loads the latest save with its loading screen and DLC check.
    // False until the menu has a save to continue; callers try again on a later tick.
    bool continue_latest_save();

  private:
    enum class Page
    {
        Main,
        Host,
        Join,
        Code,
    };

    enum Item
    {
        HostMenu,
        JoinMenu,
        HostInvite,
        HostCode,
        JoinFriend,
        JoinCode,
        CodeOk,
        Back,
        ItemCount,
    };

    bool attach(RC::Unreal::UObject* overview);
    RC::Unreal::UObject* add_button(RC::Unreal::UObject* overview, const wchar_t* label);
    RC::Unreal::UObject* add_code_box(RC::Unreal::UObject* overview);
    void on_button_event(RC::Unreal::UObject* button);
    void press(Item item);
    void show(Page page);
    void focus_page();
    std::string typed_code();

    RC::Unreal::FWeakObjectPtr m_overview;
    std::array<RC::Unreal::FWeakObjectPtr, ItemCount> m_items;
    RC::Unreal::FWeakObjectPtr m_code_box;
    Page m_page{Page::Main};
    std::optional<Item> m_pressed;
    bool m_focus_pending{};
    Choice m_choice;
    bool m_failed{};
    int m_attempts{};
    bool m_continue_missing_logged{};
    double m_next_search{};
};

} // namespace gsscoop::game
