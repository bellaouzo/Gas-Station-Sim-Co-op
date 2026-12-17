// CoopController: what the overlay, the main menu line and the Co-op tab are given to show.
#include "CoopController.h"
#include "core/GameBuild.h"
#include "core/Version.h"

#include <format>
#include <string>
#include <utility>

namespace gsscoop::game
{

void CoopController::update_ui(double now)
{
    using Mode = core::UiState::Mode;
    SessionView view;
    auto& status = view.status;
    status.kind = m_net.using_steam() ? core::UiState::TransportKind::Steam : core::UiState::TransportKind::Enet;
    if (m_session)
    {
        const bool host = m_session->role() == core::Role::Host;
        status.mode = host ? Mode::Hosting : (m_session->active() ? Mode::Connected : Mode::Joining);
        status.room_code = host ? m_host_code : std::string{};
        view.players = m_session->players();
        view.name_tags = m_sync.name_tags();
        view.markers = m_sync.markers(now);
        view.chat = m_sync.chat().lines(now);
        view.chat_open = m_sync.chat().box_open();
    }
    else if (now < m_end_notice_until)
    {
        status.mode = Mode::Ended;
        status.reason = m_end_notice;
    }
    if (m_world_join.busy())
    {
        const auto progress = m_world_join.progress(now);
        status.mode = Mode::Joining;
        status.stage = progress.stage;
        status.progress = progress.fraction;
        status.received = progress.received;
        status.total = progress.total;
        status.wait_seconds = progress.wait_seconds;
    }
    else if (m_lobby_wait && !m_session)
    {
        status.mode = Mode::Joining;
        status.stage = core::UiState::JoinStage::FindingRoom;
        status.target = m_lobby_wait->target;
    }
    if (status.mode == Mode::Joining && status.target.empty())
    {
        status.target = m_join_label;
    }
    view.version = m_version_line;
    m_ui.update(std::move(view), now);
    m_menu.set_status(with_update_line(m_ui.menu_line(now)));
    if (m_ui.panel_due(now))
    {
        publish_panel(now);
    }
}

void CoopController::publish_panel(double now)
{
    UiSnapshot settings;
    settings.steam_available = m_net.steam_available();
    settings.can_invite = m_net.can_invite();
    settings.player_name = m_config.player_name;
    settings.colour = m_config.colour;
    settings.character = m_config.character;
    settings.join_address = m_config.join_address;
    settings.room_code = m_config.room_code;
    settings.transport = m_config.transport;
    const auto& id = m_net.identity();
    settings.versions =
        std::format("mod {}, protocol {}, game build {}", core::version_label(m_update), core::k_protocol_version,
                    id.game_build ? std::to_string(id.game_build) : std::string("unknown"));
    settings.build_warning = core::untested_build_note(id.game_build);
    fill_net_stats(settings);
    fill_update(settings);
    for (const auto& info : platform::key_actions())
    {
        settings.keys.push_back({info.label, platform::key_name(m_keys.binds()[info.action]),
                                 platform::key_clash(m_keys.binds(), info.action)});
    }
    settings.capturing_key = m_keys.capturing() ? static_cast<int>(*m_keys.capturing()) : -1;
    settings.keys_note = m_keys.note();
    m_ui.publish(std::move(settings), now);
}

} // namespace gsscoop::game
