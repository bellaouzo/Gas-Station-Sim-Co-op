#pragma once
// Turns session state and events into what the player sees: the status bar, messages, the player list
// and name tags in game, and the snapshot the ImGui panel draws. Game thread only.
#include "core/Every.h"
#include "core/session/Session.h"
#include "core/UiState.h"
#include "game/ui/hud/Overlay.h"
#include "UiBridge.h"

#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::game
{

// the text with its first letter capitalized, for showing a lower-case reason on its own
std::string sentence(std::string text);

// One tick's view of the session. players and version are only read during update().
struct SessionView
{
    core::UiState::Status status; // the player count is filled in from players
    std::span<const core::PlayerView> players;
    std::vector<NameTag> name_tags;
    std::vector<MarkerTag> markers;
    std::vector<core::ChatLineView> chat;
    bool chat_open{};
    std::string_view version; // for the player list's footer
};

class SessionUi
{
  public:
    explicit SessionUi(UiBridge& bridge) : m_bridge(bridge) {}

    void install(HookRegistry& hooks, bool show_overlay, bool show_name_tags, std::filesystem::path icon_dir);

    void toast(std::string text, double now, core::ToastKind kind = core::ToastKind::Info)
    {
        m_state.toast(std::move(text), now, kind);
    }
    // call before the event is applied, so a leaving player's name is still known
    void on_event(const core::SessionEvent& event, bool is_host, double now);

    // once per tick, with or without a session: the in-game overlay and the menu line
    void update(SessionView&& view, double now);
    // The Co-op tab is being drawn and its snapshot is due: a few times a second, never while the tab is
    // hidden. Build the settings and call publish only then; the session's part comes from the last update.
    bool panel_due(double now);
    void publish(UiSnapshot settings, double now);

    // the status line for the main menu, from the last update
    core::UiState::MenuLine menu_line(double now) const { return m_state.menu_line(now); }

    UiBridge& bridge() { return m_bridge; }
    void set_list_key(const platform::KeyChord& key) { m_overlay.set_list_key(key); }

  private:
    std::string name_of(core::PlayerId id) const;

    UiBridge& m_bridge;
    core::UiState m_state;
    Overlay m_overlay;
    core::Every m_panel{0.2};
    bool m_published{};
    std::map<core::PlayerId, std::string> m_names;
};

} // namespace gsscoop::game
