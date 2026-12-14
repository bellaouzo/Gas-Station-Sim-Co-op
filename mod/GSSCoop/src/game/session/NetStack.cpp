#include "NetStack.h"

#include "common/Ini.h"
#include "common/Platform.h"
#include "core/GameBuild.h"
#include "core/Version.h"
#include "game/engine/Log.h"
#include "platform/steam/SteamApi.h"
#include "platform/steam/SteamNetworking.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <format>
#include <thread>
#include <Windows.h>

namespace gsscoop::game
{
namespace
{

constexpr double k_steam_retry = 2.0;
constexpr auto k_quit_linger = std::chrono::milliseconds(250);
constexpr platform::steam::AppId k_app_id = 1149620;

using platform::same_text;

} // namespace

TransportPref transport_pref(std::string_view text)
{
    if (same_text(text, "steam"))
    {
        return TransportPref::Steam;
    }
    if (same_text(text, "direct") || same_text(text, "enet"))
    {
        return TransportPref::Enet;
    }
    return TransportPref::Auto;
}

std::optional<std::uint64_t> steam_id_from_address(std::string_view address)
{
    constexpr std::string_view prefix = "steam:";
    if (address.size() <= prefix.size() || !same_text(address.substr(0, prefix.size()), prefix))
    {
        return std::nullopt;
    }
    const auto digits = address.substr(prefix.size());
    std::uint64_t id{};
    const auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), id);
    if (ec != std::errc{} || end != digits.data() + digits.size() || id == 0)
    {
        return std::nullopt;
    }
    return id;
}

NetStack::NetStack(const platform::Config& config) : m_pref(transport_pref(config.transport)), m_port(config.port)
{
    const double lag = config.net_lag_ms / 1000.0;
    m_loss = core::LossPolicy{0, lag, lag / 2, static_cast<double>(config.net_loss_percent),
                              static_cast<double>(config.net_duplicate_percent)};
    m_launch_lobby = net::SteamLobby::lobby_from_command_line(GetCommandLineW());
    m_identity.mod_version = core::k_mod_version;
}

NetStack::~NetStack()
{
    shutdown();
}

void NetStack::shutdown()
{
    stop();
    m_lossy.reset(); // it holds a reference to the Steam transport about to go
    m_enet.stop();
    forget_steam();
    platform::steam::shutdown();
}

void NetStack::forget_steam()
{
    m_steam.reset();
    m_lobby.reset();
    if (m_callbacks)
    {
        m_callbacks->shutdown();
    }
    m_callbacks.reset();
}

bool NetStack::steam_available() const
{
    return m_callbacks != nullptr && platform::steam::available();
}

void NetStack::try_steam(double now)
{
    if (m_callbacks || m_pref == TransportPref::Enet || now < m_next_steam_try)
    {
        return;
    }
    m_next_steam_try = now + k_steam_retry;
    std::string why;
    if (!platform::steam::init(why))
    {
        if (!m_steam_reported)
        {
            log_warn("steam",
                     std::format("Steam not ready yet ({}); invites are off until it is, ENet still works", why));
            m_steam_reported = true;
        }
        return;
    }
    platform::steam::init_relay_network_access();
    m_callbacks = std::make_unique<platform::SteamCallbacks>();
    m_lobby = std::make_unique<net::SteamLobby>(*m_callbacks);
    m_steam = std::make_unique<net::SteamTransport>(platform::steam_networking(), m_callbacks.get());
    m_steam->set_warn([](const std::string& text) { log_warn("steam", text); });
    m_identity.game_build = static_cast<std::uint32_t>(std::max(platform::steam::app_build_id(), 0));
    m_identity.dlcs = core::normalize_dlcs(platform::steam::installed_dlcs());
    log_info("steam", std::format("Steam ready as {} ({}); game build {}, {} DLC(s)", platform::steam::persona_name(),
                                  platform::steam::local_steam_id(), m_identity.game_build, m_identity.dlcs.size()));
    if (const std::string note = core::untested_build_note(m_identity.game_build); !note.empty())
    {
        log_warn("steam", note);
    }
}

void NetStack::tick(double now)
{
    try_steam(now);
    if (m_callbacks)
    {
        m_callbacks->drain();
    }
}

core::Transport* NetStack::start_host(const std::string& room, bool by_code, std::string& error)
{
    stop();
    m_multi = net::MultiTransport{};
    const bool steam = m_pref != TransportPref::Enet && steam_available();
    const bool enet = m_pref != TransportPref::Steam || !steam;
    // one spare peer, so a full session can still answer an extra player with Reject instead of silence
    if (enet && m_enet.start_host(m_port, core::k_max_players, error))
    {
        m_multi.add(m_enet);
    }
    std::string steam_error;
    if (steam && m_steam->start_host(steam_error))
    {
        m_multi.add(*m_steam);
        m_using_steam = true;
        m_lobby->create(core::k_max_players, room, by_code);
    }
    else if (steam)
    {
        log_warn("steam", "could not listen over Steam: " + steam_error);
    }
    if (m_multi.size() == 0)
    {
        error = error.empty() ? steam_error : error;
        return nullptr;
    }
    error.clear();
    return maybe_lossy(m_multi);
}

core::Transport* NetStack::start_client(std::uint64_t host_steam_id, const std::string& address, std::string& error)
{
    stop_transports();
    if (m_lobby && (host_steam_id == 0 || m_lobby->joined_host() != host_steam_id))
    {
        m_lobby->leave();
    }
    if (host_steam_id != 0)
    {
        if (!steam_available())
        {
            error = "Steam is not available";
            return nullptr;
        }
        if (!m_steam->start_client(host_steam_id, error))
        {
            return nullptr;
        }
        m_using_steam = true;
        return maybe_lossy(*m_steam);
    }
    if (!m_enet.start_client(address, m_port, error))
    {
        return nullptr;
    }
    return maybe_lossy(m_enet);
}

core::Transport* NetStack::maybe_lossy(core::Transport& inner)
{
    m_lossy.reset();
    if (!m_loss.active())
    {
        return &inner;
    }
    core::LossPolicy policy = m_loss;
    policy.seed = static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    m_lossy.emplace(inner, policy, [] { return platform::now_seconds(); });
    log_warn("net", std::format("simulating a bad connection on what we send: {} ms lag, {} ms jitter, {}% loss, "
                                "{}% duplicates (seed {})",
                                policy.lag * 1000, policy.jitter * 1000, policy.loss_percent, policy.duplicate_percent,
                                policy.seed));
    return &*m_lossy;
}

void NetStack::stop()
{
    stop_transports();
    if (m_lobby)
    {
        m_lobby->leave();
    }
}

void NetStack::stop_transports()
{
    if (m_lossy)
    {
        m_lossy->stop(); // sends what it still holds, such as a Goodbye
    }
    m_multi.stop();
    m_enet.stop();
    if (m_steam)
    {
        m_steam->stop();
    }
    m_using_steam = false;
}

void NetStack::stop_for_quit()
{
    const bool steam = m_using_steam;
    stop();
    // Steam sends from its own thread and a closing connection lingers until its queue is out; the
    // process may end first. ENet already waited for its peers in stop().
    if (steam)
    {
        std::this_thread::sleep_for(k_quit_linger);
    }
}

double NetStack::connect_timeout_seconds() const
{
    const auto timeout = m_using_steam ? net::SteamTransport::k_connect_timeout : net::EnetTransport::k_connect_timeout;
    return static_cast<double>(timeout.count()) / 1000.0;
}

bool NetStack::can_invite() const
{
    return m_lobby && m_lobby->hosting() && m_lobby->lobby_id() != 0;
}

void NetStack::invite()
{
    if (can_invite())
    {
        m_lobby->invite();
    }
    else if (steam_available())
    {
        platform::steam::open_friends_overlay();
    }
}

bool NetStack::join_lobby(std::uint64_t lobby_id)
{
    return m_lobby && m_lobby->join(lobby_id);
}

std::uint64_t NetStack::joined_lobby() const
{
    return m_lobby && m_lobby->joined_host() != 0 ? m_lobby->lobby_id() : 0;
}

bool NetStack::find_lobby_by_code(const std::string& code)
{
    return steam_available() && m_pref != TransportPref::Enet && m_lobby && m_lobby->find(code);
}

std::vector<platform::steam::FriendInLobby> NetStack::friends_in_lobbies() const
{
    if (!steam_available() || m_pref == TransportPref::Enet)
    {
        return {};
    }
    return platform::steam::friends_in_lobbies(k_app_id);
}

std::vector<net::LobbyEvent> NetStack::take_lobby_events()
{
    return m_lobby ? m_lobby->take_events() : std::vector<net::LobbyEvent>{};
}

std::optional<std::uint64_t> NetStack::take_launch_lobby()
{
    if (!steam_available())
    {
        return std::nullopt; // keep it until Steam is up
    }
    return std::exchange(m_launch_lobby, std::nullopt);
}

std::uint64_t NetStack::local_steam_id() const
{
    return platform::steam::available() ? platform::steam::local_steam_id() : 0;
}

} // namespace gsscoop::game
