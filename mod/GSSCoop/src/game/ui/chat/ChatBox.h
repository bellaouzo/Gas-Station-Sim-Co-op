#pragma once
// The line the player types into: an EditableTextBox put in the game's HUD overlay, where the chat panel
// draws (hud/ChatPanel.h). While it is open the game gets no keys or mouse (UI-only input mode), so typing
// doesn't walk or use tools. Enter sends and Escape cancels; the game gets its input back once both keys
// are up, so their release doesn't reach it either. Game thread only.
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class ChatBox
{
  public:
    enum class Outcome
    {
        None,
        Sent,
        Cancelled,
    };

    struct Step
    {
        Outcome outcome{Outcome::None};
        std::wstring text; // what was typed, when Sent
    };

    // False while a game menu has the input, or when the HUD can't take the box.
    bool open();
    Step tick();
    // Hides the box and gives the game its input back at once.
    void close();
    // Drops the widgets without touching them, for when the world is already going.
    void forget();
    bool is_open() const { return m_state != State::Closed; }
    // The box can never open in this game build; logged once.
    bool broken() const { return m_broken; }

  private:
    enum class State
    {
        Closed,
        Typing,
        Releasing, // hidden, waiting for Enter or Escape to come up
    };

    RC::Unreal::UObject* make_box(RC::Unreal::UObject* overlay);
    void place(RC::Unreal::UObject* controller);
    // The game opened something of its own, or the player clicked away from the box.
    bool lost_to_game(RC::Unreal::UObject* controller, RC::Unreal::UObject* box);
    void hide();
    void give_back();
    void fail(const std::string& why);

    RC::Unreal::FWeakObjectPtr m_controller;
    RC::Unreal::FWeakObjectPtr m_overlay;
    RC::Unreal::FWeakObjectPtr m_box;
    RC::Unreal::FWeakObjectPtr m_slot;
    State m_state{State::Closed};
    bool m_had_focus{}; // focus can take a frame to arrive, so losing it only counts after this
    int m_focus_tries{};
    bool m_enter_down{};
    bool m_escape_down{};
    bool m_broken{};
    bool m_warned_canvas{};
};

} // namespace gsscoop::game
