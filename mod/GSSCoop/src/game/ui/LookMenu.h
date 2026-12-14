#pragma once
// The Co-op look screen behind the main menu's button of that name: the colour and the character the other
// players see. A click on a row moves it to the next choice, saved to GSSCoop.ini at once. Drawn in the menu's
// own button column with the game's MainButton widgets, like KeysMenu. Game thread only.
#include <array>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::platform
{
struct Config;
}

namespace gsscoop::game
{

class LookMenu
{
  public:
    explicit LookMenu(platform::Config& config) : m_config(config) {}

    // Makes its widgets, collapsed, at the end of the overview's button box and adds them to added.
    bool build(RC::Unreal::UObject* overview, std::vector<RC::Unreal::UObject*>& added);
    void forget();
    // True when button is one of ours; the press is handled at the next tick.
    bool on_button_event(RC::Unreal::UObject* button);
    void open();
    void close();
    bool is_open() const { return m_open; }
    // True once Back closed the screen.
    bool tick();

  private:
    enum Row
    {
        Colour,
        Character,
        Back,
        RowCount,
    };

    void press(Row row);
    void save(const wchar_t* key, std::string& field, const char* value);
    void refresh();
    void rebuild_navigation();

    platform::Config& m_config;
    RC::Unreal::FWeakObjectPtr m_overview;
    RC::Unreal::FWeakObjectPtr m_title;
    RC::Unreal::FWeakObjectPtr m_note;
    std::array<RC::Unreal::FWeakObjectPtr, RowCount> m_rows;
    std::array<RC::Unreal::FWeakObjectPtr, RowCount> m_details; // none for Back
    bool m_open{};
    std::optional<Row> m_pressed;
    Row m_focus_row{Colour};
    bool m_focus_pending{};
};

} // namespace gsscoop::game
