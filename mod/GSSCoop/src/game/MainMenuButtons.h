#pragma once
// Adds "Host co-op" and "Join co-op" to the game's main menu. They are rebuilt every time the menu is,
// since they die with the menu map. Game thread only.
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class MainMenuButtons
{
  public:
    enum class Click
    {
        None,
        Host,
        Join,
    };

    // call only while the menu map is loaded; returns a click released this tick
    Click tick(double now);
    void forget();
    // Runs the menu's own Continue, which loads the latest save with its loading screen and DLC check.
    // False until the menu has a save to continue; callers try again on a later tick.
    bool continue_latest_save();

  private:
    bool attach(RC::Unreal::UObject* overview);
    RC::Unreal::UObject* add_button(RC::Unreal::UObject* overview, const wchar_t* label);
    bool released(RC::Unreal::FWeakObjectPtr& button, bool& was_down);

    RC::Unreal::FWeakObjectPtr m_overview;
    RC::Unreal::FWeakObjectPtr m_host;
    RC::Unreal::FWeakObjectPtr m_join;
    bool m_host_down{};
    bool m_join_down{};
    bool m_failed{};
    int m_attempts{};
    bool m_continue_missing_logged{};
    double m_next_search{};
};

} // namespace gsscoop::game
