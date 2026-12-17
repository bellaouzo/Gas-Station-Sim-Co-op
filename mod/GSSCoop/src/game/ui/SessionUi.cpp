#include "SessionUi.h"

#include "core/protocol/SessionMessages.h"

#include <algorithm>
#include <format>
#include <span>
#include <type_traits>
#include <utility>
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

bool same_players(std::span<const core::PlayerView> a, const std::vector<core::PlayerView>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const core::PlayerView& x, const core::PlayerView& y) {
        return x.id == y.id && x.ping_ms == y.ping_ms && x.is_local == y.is_local && x.name == y.name;
    });
}

} // namespace

std::string sentence(std::string text)
{
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z')
    {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    }
    return text;
}

void SessionUi::install(HookRegistry& hooks, bool show_overlay, bool show_name_tags, std::filesystem::path icon_dir)
{
    m_overlay.set_enabled(show_overlay, show_name_tags);
    if (show_overlay || show_name_tags)
    {
        m_overlay.install(hooks, std::move(icon_dir));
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
                toast("Joined the host's game", now, core::ToastKind::Join);
            }
            else if constexpr (std::is_same_v<T, core::ev::Rejected>)
            {
                const bool version =
                    e.reason == core::RejectReason::Version || e.reason == core::RejectReason::ModVersion;
                toast(std::format("Host refused the join: {}",
                                  version && !e.message.empty() ? e.message : core::reject_reason_text(e.reason)),
                      now, core::ToastKind::Error);
            }
            else if constexpr (std::is_same_v<T, core::ev::RemoteJoined>)
            {
                m_names[e.player.id] = e.player.name;
                toast(e.player.name + (e.rejoined ? " is back" : " joined"), now, core::ToastKind::Join);
            }
            else if constexpr (std::is_same_v<T, core::ev::RemoteLeft>)
            {
                if (e.held)
                {
                    toast(name_of(e.id) + " lost connection; their slot is kept for 5 min", now,
                          core::ToastKind::Warning);
                }
                else if (e.timed_out)
                {
                    toast(name_of(e.id) + " lost connection", now, core::ToastKind::Warning);
                }
                else
                {
                    toast(name_of(e.id) + " left", now, core::ToastKind::Leave);
                }
                m_names.erase(e.id);
            }
            else if constexpr (std::is_same_v<T, core::ev::DlcMismatch>)
            {
                toast(dlc_text(e, is_host), now, core::ToastKind::Warning);
            }
            else if constexpr (std::is_same_v<T, core::ev::Ended>)
            {
                if (e.reached_host)
                {
                    toast(sentence(e.reason), now, core::ToastKind::Warning);
                }
                else
                {
                    toast(sentence(e.reason), now, core::ToastKind::Error);
                }
            }
        },
        event);
}

void SessionUi::update(SessionView&& view, double now)
{
    // The frame is kept and only the parts that changed are written; positions and fades change every tick.
    OverlayFrame& frame = m_overlay.frame();
    const bool active = view.status.mode != core::UiState::Mode::Off;
    view.status.players = active ? static_cast<int>(view.players.size()) : 0;
    if (!(view.status == m_state.status()))
    {
        m_state.set_status(std::move(view.status));
        frame.status = active ? m_state.status_view() : core::UiState::StatusView{};
    }
    if (!same_players(view.players, m_state.players()))
    {
        frame.players.assign(view.players.begin(), view.players.end());
        m_state.set_players(frame.players);
        for (const auto& p : frame.players)
        {
            m_names[p.id] = p.name;
        }
    }
    frame.toasts = m_state.visible_toasts(now);
    frame.name_tags = std::move(view.name_tags);
    frame.markers = std::move(view.markers);
    frame.chat = std::move(view.chat);
    frame.chat_open = view.chat_open;
    if (frame.version != view.version)
    {
        frame.version = view.version;
    }
    m_overlay.frame_set();
}

bool SessionUi::panel_due(double now)
{
    if (!m_bridge.watched())
    {
        m_panel.reset(); // the first draw after a while gets a new snapshot on the next tick
        // one snapshot before the tab is ever opened, so its first frame has the settings
        return !std::exchange(m_published, true);
    }
    m_published = true;
    return m_panel.due(now);
}

void SessionUi::publish(UiSnapshot settings, double now)
{
    using Mode = core::UiState::Mode;
    UiSnapshot snap = std::move(settings);
    snap.status_line = m_state.status_line();
    snap.mode = m_state.mode();
    snap.in_session = snap.mode != Mode::Off && snap.mode != Mode::Ended;
    snap.is_host = snap.mode == Mode::Hosting;
    snap.players = m_state.players();
    snap.toasts = m_state.toast_texts(now);
    m_bridge.publish(std::move(snap));
}

} // namespace gsscoop::game
