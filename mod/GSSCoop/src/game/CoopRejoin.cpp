// CoopController: a client that lost the host gets back in with the same player id. The host keeps the slot
// for core::k_rejoin_grace; the ticket in config/rejoin.txt also covers a crash and restart.
#include "common/Platform.h"
#include "CoopController.h"
#include "game/engine/Log.h"

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>

namespace gsscoop::game
{
namespace
{

constexpr double k_ticket_refresh = 30.0;
constexpr int k_escape_key = 0x1B;
constexpr const char* k_rejoin_toast = "Lost the host. Rejoining... (Esc to stop)";

std::int64_t unix_now()
{
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::filesystem::path ticket_path(const platform::Config& config)
{
    return config.path.parent_path() / "rejoin.txt";
}

} // namespace

std::uint64_t CoopController::saved_rejoin_token()
{
    std::ifstream in(ticket_path(m_config), std::ios::binary);
    if (!in)
    {
        return 0;
    }
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto ticket = core::parse_ticket(text, unix_now());
    if (ticket)
    {
        log_info("session", "asking the host for the slot this game had before it lost the connection");
    }
    return ticket ? ticket->token : 0;
}

void CoopController::write_ticket()
{
    m_ticket.expires = unix_now() + static_cast<std::int64_t>(core::k_rejoin_grace);
    std::ofstream out(ticket_path(m_config), std::ios::binary | std::ios::trunc);
    out << core::format_ticket(m_ticket);
    if (!out)
    {
        log_warn("session", "could not write config/rejoin.txt; a crash will not get this slot back");
    }
}

void CoopController::forget_rejoin()
{
    m_rejoin.stop();
    m_ticket = {};
    m_rejoin_pose.reset();
    std::error_code ec;
    std::filesystem::remove(ticket_path(m_config), ec);
}

void CoopController::on_welcomed(const core::ev::Welcomed& e, double now)
{
    const bool back = m_sent_token != 0 && e.rejoin_token == m_sent_token;
    const bool was_rejoining = m_rejoin.active();
    m_rejoin.stop();
    m_ticket = core::RejoinTicket{
        e.rejoin_token, 0, m_net.joined_lobby(), m_join_target.steam_id, m_join_target.address, m_join_target.room};
    write_ticket();
    m_next_ticket_write = now + k_ticket_refresh;
    if (was_rejoining)
    {
        m_end_notice_until = 0;
    }
    if (back)
    {
        log_info("session", std::format("the host kept this player's slot; back as player {}", e.your_id));
        if (m_rejoin_pose && m_local.teleport(*m_rejoin_pose, now))
        {
            log_info("session", "moved back to where the connection dropped");
        }
        else if (m_rejoin_pose)
        {
            log_warn("session", "could not move the player back to where the connection dropped");
        }
    }
    m_rejoin_pose.reset();
}

void CoopController::on_session_ended(const core::ev::Ended& e, double now)
{
    const bool again = core::should_rejoin(e) && m_ticket.token != 0;
    // a rejoin attempt that never got in keeps the ticket for the next one
    const bool retrying = m_rejoin.active() && !e.was_joined;
    if (again)
    {
        m_rejoin_pose = m_local.sample(now);
    }
    leave_host(e.reason, e.was_joined, now, again || retrying);
    if (!again)
    {
        return;
    }
    write_ticket();
    m_rejoin.start(now + core::k_rejoin_grace);
    m_end_notice = k_rejoin_toast;
    m_end_notice_until = now + core::k_rejoin_grace;
    m_ui.toast(k_rejoin_toast, now, core::ToastKind::Warning);
    log_info("session", std::format("lost the host; trying to rejoin every {:.0f} s for up to {:.0f} min",
                                    core::k_rejoin_retry_seconds, core::k_rejoin_grace / 60));
}

void CoopController::stop_rejoining(std::string_view why, double now)
{
    if (!m_rejoin.active())
    {
        return;
    }
    log_info("session", std::format("stopped rejoining the host ({})", why));
    m_pending_join = false;
    if (m_pending_lobby && *m_pending_lobby == m_ticket.lobby)
    {
        m_pending_lobby.reset();
    }
    forget_rejoin();
    m_end_notice_until = 0;
    m_ui.toast(std::format("Stopped rejoining: {}", why), now);
}

void CoopController::tick_rejoin(double now)
{
    if (m_session && m_session->role() == core::Role::Client && m_session->active() && m_ticket.token != 0 &&
        now >= m_next_ticket_write)
    {
        m_next_ticket_write = now + k_ticket_refresh;
        write_ticket();
    }
    if (!m_rejoin.active())
    {
        return;
    }
    if (platform::key_held(k_escape_key) && platform::own_window_has_focus())
    {
        stop_rejoining("Esc pressed", now);
        leave("rejoin stopped with Esc", now);
        return;
    }
    if (m_rejoin.expired(now))
    {
        log_warn("session", "could not get back into the host's game; its hold on this slot has run out");
        stop_rejoining("the host did not answer in time", now);
        return;
    }
    const bool idle = !m_session && !m_world_join.busy() && !m_lobby_wait && !m_pending_lobby && !m_pending_join &&
                      m_local.map_name(now).starts_with("Menu");
    if (m_rejoin.due(now, idle))
    {
        rejoin_attempt(now);
    }
}

void CoopController::rejoin_attempt(double now)
{
    log_info("session", std::format("rejoining the host, attempt {}", m_rejoin.attempts()));
    m_ui.toast(k_rejoin_toast, now, core::ToastKind::Warning);
    if (m_ticket.lobby != 0 && m_net.steam_available())
    {
        m_pending_lobby = m_ticket.lobby; // handle_lobby joins it as for an invite
        m_invite_continue_at = 0;
        return;
    }
    if (m_config.load_host_world)
    {
        start_join(rejoin_target(), now);
        return;
    }
    // the old way joins from the player's own world, so the latest save loads first
    m_pending_join = m_menu.continue_latest_save();
}

WorldJoin::Host CoopController::rejoin_target() const
{
    return WorldJoin::Host{m_ticket.steam_id, m_ticket.address, m_ticket.room};
}

} // namespace gsscoop::game
