#include "SessionUi.h"

#include <format>
#include <type_traits>
#include <variant>

namespace gsscoop::game
{
namespace
{

std::string dlc_text(const core::ev::DlcMismatch& e, bool is_host)
{
    const auto& mine = is_host ? e.only_host : e.only_client;
    const auto& theirs = is_host ? e.only_client : e.only_host;
    const std::string who = is_host ? e.name : "The host";
    if (!theirs.empty() && !mine.empty())
    {
        return std::format("{} has different DLCs; DLC content won't match", who);
    }
    if (!theirs.empty())
    {
        return std::format("{} has {} DLC you don't; its content won't sync", who, theirs.size());
    }
    return std::format("{} is missing {} of your DLC; its content won't sync", who, mine.size());
}

} // namespace

void SessionUi::install(HookRegistry& hooks, bool show_overlay, bool show_name_tags)
{
    m_overlay.set_enabled(show_overlay, show_name_tags);
    if (show_overlay || show_name_tags)
    {
        m_overlay.install(hooks);
    }
}

std::string SessionUi::name_of(core::PlayerId id) const
{
    const auto it = m_names.find(id);
    return it != m_names.end() ? it->second : std::format("Player {}", id);
}

void SessionUi::on_event(const core::SessionEvent& event, bool is_host, double now)
{
    std::visit(
        [&](const auto& e) {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, core::ev::Welcomed>)
            {
                toast("Joined the host's game", now);
            }
            else if constexpr (std::is_same_v<T, core::ev::Rejected>)
            {
                toast(std::format("Host refused the join: {}", core::reject_reason_text(e.reason)), now);
            }
            else if constexpr (std::is_same_v<T, core::ev::RemoteJoined>)
            {
                m_names[e.player.id] = e.player.name;
                toast(std::format("{} joined", e.player.name), now);
            }
            else if constexpr (std::is_same_v<T, core::ev::RemoteLeft>)
            {
                toast(std::format(e.timed_out ? "{} lost connection" : "{} left", name_of(e.id)), now);
                m_names.erase(e.id);
            }
            else if constexpr (std::is_same_v<T, core::ev::DlcMismatch>)
            {
                toast(dlc_text(e, is_host), now);
            }
            else if constexpr (std::is_same_v<T, core::ev::Ended>)
            {
                toast(e.reached_host ? std::format("Session ended: {}", e.reason) : "Could not reach the host", now);
            }
        },
        event);
}

void SessionUi::update(const SessionView& view, const UiSnapshot& settings, double now)
{
    const auto kind = view.steam ? core::UiState::TransportKind::Steam : core::UiState::TransportKind::Enet;
    const int count = view.mode == core::UiState::Mode::Off ? 0 : static_cast<int>(view.players.size());
    m_state.set_status(view.mode, kind, count, view.detail);
    m_state.set_players(view.players);
    for (const auto& p : view.players)
    {
        m_names[p.id] = p.name;
    }

    OverlayFrame frame;
    const bool active = view.mode != core::UiState::Mode::Off;
    frame.status_line = active ? m_state.status_line() : std::string{};
    frame.toasts = m_state.visible_toasts(now);
    frame.players = view.players;
    frame.name_tags = view.name_tags;
    m_overlay.set_frame(std::move(frame));

    UiSnapshot snap = settings;
    snap.status_line = m_state.status_line();
    snap.mode = view.mode;
    snap.in_session = active && view.mode != core::UiState::Mode::Ended;
    snap.is_host = view.mode == core::UiState::Mode::Hosting;
    snap.steam_available = view.steam_available;
    snap.can_invite = view.can_invite;
    snap.players = view.players;
    snap.toasts = m_state.visible_toasts(now);
    m_bridge.publish(std::move(snap));
}

} // namespace gsscoop::game
