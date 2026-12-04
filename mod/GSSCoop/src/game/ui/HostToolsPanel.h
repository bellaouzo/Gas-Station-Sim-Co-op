#pragma once
// The "Host tools" tab in the UE4SS window. render() runs on the GUI thread, so it only reads bridge
// snapshots and queues commands; it never touches UObjects or the controller.
#include "core/tools/Pins.h"
#include "HostToolsBridge.h"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::game
{

class HostToolsPanel
{
  public:
    // pins_file: where pinned rows are kept between runs
    HostToolsPanel(HostToolsBridge& bridge, std::filesystem::path pins_file);

    void render();

  private:
    void render_top_bar(const HostToolsView& view, const std::vector<std::size_t>& found);
    void render_nav(const HostToolsView& view, float height);
    void render_main(const HostToolsView& view, const std::vector<std::size_t>& found, float height);
    void render_quick(const HostToolsView& view);
    void render_rows(const HostToolsView& view, const std::vector<std::size_t>& found);
    void render_row(const core::ToolRow& row, bool top);
    void render_side(const HostToolsView& view, float height);
    void render_confirm(const HostToolsView& view);

    // Runs a row: queued for the game thread, or the confirm popup first for a save restore.
    void run(const core::ToolRow& row, core::GiveAmount amount);
    const core::ToolRow* find(const HostToolsView& view, const std::string& id) const;
    void toggle_pin(const std::string& id);

    HostToolsBridge& m_bridge;
    std::filesystem::path m_pins_file;
    core::Pins m_pins;
    std::array<char, 128> m_query{};
    core::GiveAmount m_amount{core::GiveAmount::Ten};
    std::optional<core::ToolCategory> m_category; // none: Everything
    std::string m_confirm;                        // a restore row waiting for its confirm
    bool m_open_confirm{};
    int m_last_frame{-10};
    bool m_focus_search{};
};

} // namespace gsscoop::game
