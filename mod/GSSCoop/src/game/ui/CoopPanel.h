#pragma once
// The "Co-op" tab in the UE4SS window. render() runs on the GUI thread, so it only reads bridge
// snapshots and queues commands; it never touches UObjects or the controller.
#include "UiBridge.h"

#include <array>
#include <string>

namespace gsscoop::game
{

class CoopPanel
{
  public:
    explicit CoopPanel(UiBridge& bridge) : m_bridge(bridge) {}

    void render();

  private:
    void sync_fields(const UiSnapshot& snap);
    void render_update(const UiSnapshot& snap);
    void render_settings(const UiSnapshot& snap);
    void render_style(const UiSnapshot& snap);
    void render_actions(const UiSnapshot& snap);
    void render_players(const UiSnapshot& snap);
    void render_toasts(const UiSnapshot& snap);
    void render_network(const UiSnapshot& snap);
    void render_keys(const UiSnapshot& snap);
    void render_footer(const UiSnapshot& snap);

    UiBridge& m_bridge;
    std::array<char, 64> m_name{};
    std::array<char, 128> m_address{};
    std::array<char, 64> m_room{};
    // Last values seen in a snapshot; a field is only overwritten when these change and it isn't being edited.
    std::string m_seen_name;
    std::string m_seen_address;
    std::string m_seen_room;
    bool m_editing_name{};
    bool m_editing_address{};
    bool m_editing_room{};
};

} // namespace gsscoop::game
