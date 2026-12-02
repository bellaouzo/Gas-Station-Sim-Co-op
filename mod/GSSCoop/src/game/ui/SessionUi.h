#pragma once
// Turns session state and events into what the player sees: the status line, messages, the player list
// and name tags in game, and the snapshot the ImGui panel draws. Game thread only.
#include "Overlay.h"
#include "UiBridge.h"
#include "core/session/Session.h"
#include "core/UiState.h"

#include <map>
#include <string>
#include <vector>

namespace gsscoop::game
{

struct SessionView
{
    core::UiState::Mode mode{core::UiState::Mode::Off};
    bool steam{};
    std::string detail;
    std::vector<core::PlayerView> players;
    std::vector<NameTag> name_tags;
    bool steam_available{};
    bool can_invite{};
};

class SessionUi
{
  public:
    explicit SessionUi(UiBridge& bridge) : m_bridge(bridge) {}

    void install(HookRegistry& hooks, bool show_overlay, bool show_name_tags);

    void toast(std::string text, double now) { m_state.toast(std::move(text), now); }
    // call before the event is applied, so a leaving player's name is still known
    void on_event(const core::SessionEvent& event, bool is_host, double now);

    // once per tick, with or without a session
    void update(const SessionView& view, const UiSnapshot& settings, double now);

    UiBridge& bridge() { return m_bridge; }

  private:
    std::string name_of(core::PlayerId id) const;

    UiBridge& m_bridge;
    core::UiState m_state;
    Overlay m_overlay;
    std::map<core::PlayerId, std::string> m_names;
};

} // namespace gsscoop::game
