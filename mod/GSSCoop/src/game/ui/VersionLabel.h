#pragma once
// The GSSCoop version in the bottom left corner of the main menu, one line above the game's own version, and in
// the same corner of the pause menu. Both are made again each time the game makes its menu. Game thread only.
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookRegistry;

class VersionLabel
{
  public:
    void install(HookRegistry& hooks);
    // overview is the live MainMenuOverviewWidgetBP; nothing happens if the label is on it already
    void attach_main_menu(RC::Unreal::UObject* overview);
    void set_text(std::string text);

  private:
    void on_pause_menu(RC::Unreal::UObject* container);

    RC::Unreal::FWeakObjectPtr m_main_menu;
    RC::Unreal::FWeakObjectPtr m_main_label;
    RC::Unreal::FWeakObjectPtr m_pause_menu;
    RC::Unreal::FWeakObjectPtr m_pause_label;
    std::vector<std::pair<const char*, std::string>> m_look; // the game's version text: font and colours
    std::string m_text;
    bool m_main_logged{};
    bool m_pause_logged{};
};

} // namespace gsscoop::game
