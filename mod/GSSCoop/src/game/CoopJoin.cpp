// CoopController: starting sessions, and the ways a client gets to a host (menu, invites, the Co-op tab).
#include "common/Ini.h"
#include "common/Platform.h"
#include "CoopController.h"
#include "core/protocol/SessionMessages.h"
#include "core/session/RoomCode.h"
#include "game/engine/Log.h"
#include "platform/steam/SteamApi.h"

#include <format>
#include <random>
#include <string_view>
#include <type_traits>
#include <Unreal/World.hpp>
#include <utility>
#include <variant>

namespace gsscoop::game
{

void CoopController::start(core::Role role, double now, bool by_code)
{
    stop_rejoining(role == core::Role::Host ? "hosting instead" : "joining again by hand", now);
    if (role == core::Role::Client)
    {
        start_client(0, now);
        return;
    }
    if (!in_game_world(now))
    {
        log_warn("session", "no world loaded yet; load your save first");
        m_ui.toast("Load your save first, then host", now, core::ToastKind::Warning);
        return;
    }
    std::string room = m_config.room_code;
    if (by_code)
    {
        room = core::normalize_room_code(room);
        if (room.empty())
        {
            room = core::make_room_code((std::uint64_t{std::random_device{}()} << 32) | std::random_device{}());
        }
    }
    m_host_code = by_code ? room : std::string{};
    std::string error;
    core::Transport* transport = m_net.start_host(room, by_code, error);
    if (!begin_session(core::Role::Host, transport, error, room, now))
    {
        m_host_code.clear();
        return;
    }
    if (by_code)
    {
        const bool copied = platform::copy_to_clipboard(room);
        log_info("session", std::format("hosting with room code {}", room));
        m_ui.toast(std::format("Room code {}{}", room, copied ? " (copied)" : ""), now);
        m_ui.toast(m_net.using_steam() ? std::string("Friends pick Join co-op, then Join with a room code")
                                       : std::string("No Steam: players also need your IP address"),
                   now);
    }
}

void CoopController::join_by_code(const std::string& typed, double now)
{
    const std::string code = core::normalize_room_code(typed);
    if (code.empty() || m_session || m_world_join.busy() || m_lobby_wait || !has_save_to_join(now))
    {
        return;
    }
    stop_rejoining("joining by room code", now);
    if (m_net.find_lobby_by_code(code))
    {
        log_info("steam", std::format("looking for a game with room code {}", code));
        m_ui.toast(std::format("Looking for room code {}...", code), now);
        m_lobby_wait = LobbyWait{"room " + code, now};
        return;
    }
    log_info("session", std::format("no Steam search; joining {} with room code {}", m_config.join_address, code));
    start_client(0, now, code);
}

void CoopController::start_client(std::uint64_t host_steam_id, double now, std::optional<std::string> lobby_room)
{
    const std::uint64_t host = host_steam_id ? host_steam_id : steam_id_from_address(m_config.join_address).value_or(0);
    m_join_label = !host ? host_address() : m_join_name.empty() ? std::string("via Steam") : m_join_name;
    m_join_name.clear();
    start_join(WorldJoin::Host{host, m_config.join_address, lobby_room.value_or(m_config.room_code)}, now);
}

void CoopController::start_join(const WorldJoin::Host& target, double now)
{
    m_join_target = target;
    if (!m_config.load_host_world)
    {
        join_host(target, now);
        return;
    }
    if (m_world_join.busy())
    {
        return;
    }
    if (m_session)
    {
        stop("loading the host's world");
    }
    core::SessionConfig config{core::Role::Client, shown_name(), m_net.identity()};
    config.room = target.room;
    m_world_join.begin(target, std::move(config), m_local.map_name(now), now);
}

void CoopController::join_host(const WorldJoin::Host& host, double now)
{
    if (!in_game_world(now))
    {
        log_warn("session", "no world loaded yet; load your save first");
        m_ui.toast("Load your save first, then join", now, core::ToastKind::Warning);
        return;
    }
    if (!m_client_saves.before_join())
    {
        return;
    }
    std::string error;
    core::Transport* transport = m_net.start_client(host.steam_id, host.address, error);
    if (!begin_session(core::Role::Client, transport, error, host.room, now))
    {
        m_client_saves.after_leave();
    }
}

bool CoopController::has_save_to_join(double now)
{
    if (m_config.load_host_world || m_client_saves.has_save_to_join())
    {
        return true;
    }
    log_warn("session", "LoadHostStation is off, so you join from a world of your own, and you have no save to "
                        "load one from. Start a new game, then join from it.");
    m_ui.toast("LoadHostStation is off: start a game of your own, then join from it", now, core::ToastKind::Warning);
    return false;
}

void CoopController::tick_world_join(double now)
{
    if (!m_world_join.busy())
    {
        return;
    }
    m_world_join.tick(now, m_local.map_name(now), in_game_world(now), m_local.world(now));
    if (const auto host = m_world_join.take_ready())
    {
        join_host(*host, now);
    }
}

void CoopController::handle_lobby(double now)
{
    constexpr double k_lobby_timeout = 30.0;
    if (m_lobby_wait && now - m_lobby_wait->since > k_lobby_timeout)
    {
        m_lobby_wait.reset();
        log_warn("steam", "Steam never answered the lobby search or join");
        m_ui.toast("Could not join: Steam did not answer", now, core::ToastKind::Error);
    }
    if (const auto lobby = m_net.take_launch_lobby())
    {
        log_info("steam", std::format("started from an invite to lobby {}", *lobby));
        m_pending_lobby = lobby;
    }
    for (const auto& event : m_net.take_lobby_events())
    {
        std::visit(
            [&](const auto& e) {
                using T = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<T, net::lobby_ev::Hosting>)
                {
                    log_info("steam", std::format("lobby {} is open to friends", e.lobby_id));
                    if (std::exchange(m_invite_when_hosting, false))
                    {
                        m_net.invite();
                    }
                }
                else if constexpr (std::is_same_v<T, net::lobby_ev::HostFailed>)
                {
                    log_warn("steam", "no lobby, so no invites: " + e.reason);
                    m_ui.toast("Steam invites unavailable: " + e.reason, now, core::ToastKind::Warning);
                }
                else if constexpr (std::is_same_v<T, net::lobby_ev::InviteAccepted>)
                {
                    log_info("steam", std::format("invite to lobby {} accepted", e.lobby_id));
                    stop_rejoining("joining a friend's game", now);
                    if (m_session)
                    {
                        stop("joining a friend's game");
                    }
                    m_world_join.cancel("joining another game");
                    m_lobby_wait.reset();
                    m_pending_lobby = e.lobby_id;
                    m_invite_continue_at = 0;
                    m_join_name.clear();
                    m_ui.toast("Joining your friend's game...", now);
                }
                else if constexpr (std::is_same_v<T, net::lobby_ev::JoinReady>)
                {
                    m_lobby_wait.reset();
                    // a lobby found by room code does not carry the code
                    const bool rejoining = m_rejoin.active() && e.lobby_id == m_ticket.lobby && e.room.empty();
                    start_client(e.host_steam_id, now, rejoining ? m_ticket.room : e.room);
                }
                else if constexpr (std::is_same_v<T, net::lobby_ev::JoinFailed>)
                {
                    m_lobby_wait.reset();
                    log_warn("steam", "could not join the lobby: " + e.reason);
                    m_ui.toast("Could not join: " + e.reason, now, core::ToastKind::Error);
                    if (e.gone)
                    {
                        stop_rejoining("the host's game is gone", now);
                    }
                }
                else if constexpr (std::is_same_v<T, net::lobby_ev::HostLeft>)
                {
                    // Steam notices a closed or crashed game here, often before the connection times out.
                    log_info("steam", std::format("the host left lobby {}", e.lobby_id));
                    if (m_session && m_session->role() == core::Role::Client)
                    {
                        leave_host(core::host_leave_text(core::LeaveReason::LeftWorld), m_session->active(), now);
                    }
                    else if (m_rejoin.active())
                    {
                        m_left_host_world = m_world_join.cancel("the host left") || m_left_host_world;
                        stop_rejoining("the host left the game", now);
                    }
                }
            },
            event);
    }
    if (!m_pending_lobby || m_session || m_world_join.busy() || m_lobby_wait || !m_net.steam_available())
    {
        return;
    }
    if (!m_config.load_host_world && !in_game_world(now))
    {
        return; // the old way: the client joins from its own world, so a save loads first
    }
    const std::uint64_t lobby = *std::exchange(m_pending_lobby, std::nullopt);
    if (has_save_to_join(now))
    {
        log_info("steam", std::format("joining lobby {}", lobby));
        m_invite_continue_at = 0;
        if (m_net.join_lobby(lobby))
        {
            m_lobby_wait = LobbyWait{m_join_name.empty() ? std::string{} : m_join_name + "'s game", now};
        }
    }
}

bool CoopController::find_hosting_friend(double now)
{
    const auto friends = m_net.friends_in_lobbies();
    if (friends.empty())
    {
        return false;
    }
    const auto& host = friends.front();
    log_info("steam",
             std::format("{} friend(s) in a lobby; joining {} (lobby {})", friends.size(), host.name, host.lobby_id));
    m_ui.toast("Joining " + host.name + "...", now);
    m_join_name = host.name;
    m_pending_lobby = host.lobby_id;
    m_invite_continue_at = 0;
    return true;
}

std::string CoopController::shown_name() const
{
    return platform::shown_name(m_config.player_name, platform::steam::persona_name());
}

bool CoopController::in_game_world(double now)
{
    const std::string map = m_local.map_name(now);
    if (map.empty() || map.starts_with("Menu") || m_local.pawn(now) == nullptr)
    {
        m_loading_since.reset();
        m_load_wait_warned = false;
        return false;
    }
    return !save_still_loading(now);
}

// The pawn exists about a second before the save's money and clock are applied. A session started in
// that gap took the loaded money for a sale and paid it into the shared wallet again.
bool CoopController::save_still_loading(double now)
{
    constexpr double k_max_wait = 30.0;
    const auto loading = m_local.game_loading(now);
    if (!loading)
    {
        if (!std::exchange(m_load_flag_warned, true))
        {
            log_warn("game", "can't read GSSGameInstance.bIsGameLoading; co-op starts as soon as the player exists");
        }
        return false;
    }
    if (!*loading)
    {
        if (const auto since = std::exchange(m_loading_since, std::nullopt))
        {
            log_info("game", std::format("the save finished loading {:.1f} s after the player appeared", now - *since));
        }
        return false;
    }
    if (!m_loading_since)
    {
        m_loading_since = now;
    }
    if (now - *m_loading_since < k_max_wait)
    {
        return true;
    }
    if (!std::exchange(m_load_wait_warned, true))
    {
        log_warn("game",
                 std::format("the game still says it is loading after {:.0f} s; starting co-op anyway", k_max_wait));
    }
    return false;
}

void CoopController::handle_menu(double now)
{
    if (m_session)
    {
        return;
    }
    if (in_game_world(now))
    {
        if (std::exchange(m_pending_host, false))
        {
            const bool by_code = std::exchange(m_pending_host_code, false);
            m_invite_when_hosting = !by_code && !std::exchange(m_auto_hosting, false);
            start(core::Role::Host, now, by_code);
        }
        else if (std::exchange(m_pending_join, false))
        {
            if (m_rejoin.active())
            {
                start_join(rejoin_target(), now);
            }
            else
            {
                start_client(0, now);
            }
        }
        return;
    }
    if (!m_local.map_name(now).starts_with("Menu"))
    {
        return;
    }
    const auto choice = m_menu.tick(now);
    const bool map_picked = m_menu.take_map_picked();
    if (choice.click == MainMenuButtons::Click::Cancel)
    {
        m_world_join.cancel("cancelled from the menu");
        stop_rejoining("cancelled from the menu", now);
        m_ui.toast("Join cancelled", now);
        return;
    }
    if (m_world_join.busy())
    {
        return; // the menu stays attached for its Continue; clicks wait
    }
    if (m_auto != AutoStart::Off)
    {
        handle_auto_start(now);
        return;
    }
    if (map_picked && std::exchange(m_host_new_game, false) && start_new_world())
    {
        log_info("session", "a new game is starting; hosting it as soon as the world is up, intro and all");
        m_pending_host = true;
        m_pending_host_code = false;
    }
    // Without LoadHostStation an invite accepted here loads the latest save, then handle_lobby joins.
    // If the save never starts loading (still on the menu), Continue runs again after a while.
    constexpr double k_continue_retry = 10.0;
    const bool may_continue = m_invite_continue_at == 0 || now - m_invite_continue_at > k_continue_retry;
    if (!m_config.load_host_world && m_pending_lobby && may_continue)
    {
        if (!has_save_to_join(now))
        {
            m_pending_lobby.reset();
            return;
        }
        if (m_menu.continue_latest_save())
        {
            log_info("steam", "loading your latest save to join the invite");
            m_invite_continue_at = now;
            return;
        }
    }
    switch (choice.click)
    {
    case MainMenuButtons::Click::HostLatest:
        m_pending_host = m_menu.continue_latest_save();
        m_pending_host_code = false;
        break;
    case MainMenuButtons::Click::OpenWorlds:
    case MainMenuButtons::Click::HostWorld:
    case MainMenuButtons::Click::HostWorldCode:
    case MainMenuButtons::Click::NewWorld:
    case MainMenuButtons::Click::WantSaves:
    case MainMenuButtons::Click::ImportSave:
    case MainMenuButtons::Click::RenameWorld:
    case MainMenuButtons::Click::DeleteWorld:
        handle_world_choice(choice, now);
        break;
    case MainMenuButtons::Click::JoinFriend:
        handle_join_click(now);
        break;
    case MainMenuButtons::Click::JoinCode:
        join_by_code(choice.code, now);
        break;
    case MainMenuButtons::Click::Update:
        install_update();
        break;
    case MainMenuButtons::Click::None:
    case MainMenuButtons::Click::Cancel:
        break;
    }
}

void CoopController::handle_join_click(double now)
{
    stop_rejoining("joining again by hand", now);
    if (m_lobby_wait || !has_save_to_join(now) || m_pending_lobby || find_hosting_friend(now))
    {
        return; // a pending invite is picked up by handle_lobby
    }
    if (m_net.steam_available())
    {
        log_info("steam", "no friend is hosting a co-op game; opening the friends list");
        m_net.invite(); // no lobby yet, so this opens the friends list
        return;
    }
    if (m_config.load_host_world)
    {
        start_client(0, now); // ENet to HostAddress: fetch the host's world from here
        return;
    }
    m_pending_join = true;
    m_menu.continue_latest_save();
}

void CoopController::read_auto_start()
{
    const std::string value = platform::env_var("GSSCOOP_AUTO");
    if (value.empty())
    {
        return;
    }
    const std::string_view text = value;
    const auto colon = text.find(':');
    const std::string_view mode = text.substr(0, colon);
    if (platform::same_text(mode, "host") && colon == std::string_view::npos)
    {
        m_auto = AutoStart::Host;
    }
    else if (platform::same_text(mode, "join"))
    {
        m_auto = AutoStart::Join;
        if (colon != std::string_view::npos)
        {
            m_config.join_address = std::string(text.substr(colon + 1));
        }
    }
    else
    {
        log_warn("session", std::format("GSSCOOP_AUTO='{}' is not host, join or join:<address>; ignored", value));
        return;
    }
    log_info("session", std::format("GSSCOOP_AUTO={}: will {} from the main menu", value,
                                    m_auto == AutoStart::Host ? "host" : "join " + m_config.join_address));
}

void CoopController::handle_auto_start(double now)
{
    if (m_auto == AutoStart::Join && m_config.load_host_world)
    {
        m_auto = AutoStart::Off;
        start_client(0, now);
        return;
    }
    // Hosting, or joining without LoadHostStation, starts in the player's own latest save. The menu
    // enables Continue a moment after it opens, so this waits for it.
    if (!m_menu.continue_latest_save())
    {
        return;
    }
    log_info("session", "GSSCOOP_AUTO: loading your latest save");
    if (m_auto == AutoStart::Host)
    {
        m_pending_host = true;
        m_auto_hosting = true;
    }
    else
    {
        m_pending_join = true;
    }
    m_auto = AutoStart::Off;
}

} // namespace gsscoop::game
