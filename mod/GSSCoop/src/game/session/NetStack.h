#pragma once
// Owns every transport and the Steam lobby, and picks which ones a session runs on. A host listens on
// ENet and Steam together unless the ini says otherwise. Game thread only.
#include "core/Every.h"
#include "core/protocol/SessionMessages.h"
#include "core/Transport.h"
#include "net/EnetTransport.h"
#include "net/LossyTransport.h"
#include "net/MultiTransport.h"
#include "net/SteamLobby.h"
#include "net/SteamTransport.h"
#include "platform/Config.h"
#include "platform/steam/SteamApi.h"
#include "platform/steam/SteamCallbacks.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::game
{

enum class TransportPref
{
    Auto,
    Steam,
    Enet,
};

TransportPref transport_pref(std::string_view text);
// "steam:<64-bit id>", or nullopt for anything else (an IP or host name)
std::optional<std::uint64_t> steam_id_from_address(std::string_view address);

class NetStack
{
  public:
    explicit NetStack(const platform::Config& config);
    ~NetStack();

    NetStack(const NetStack&) = delete;
    NetStack& operator=(const NetStack&) = delete;

    // retries Steam until the game has it up, and runs queued Steam callbacks
    void tick(double now);
    // before the engine tears Steam down
    void shutdown();

    // Both return the transport the Session should use, or null with error set. Anything running is stopped.
    // room goes into the Steam lobby, so invited friends join with it. by_code makes the lobby public
    // and findable by the code instead.
    core::Transport* start_host(const std::string& room, bool by_code, std::string& error);
    // A client stays in the Steam lobby it joined for this host, so it hears when the host leaves it.
    core::Transport* start_client(std::uint64_t host_steam_id, const std::string& address, std::string& error);
    // closes every connection and leaves the lobby
    void stop();
    // closes every connection but stays in a joined lobby, between fetching the host's save and joining
    void stop_transports();
    // stop(), then gives Steam a moment to send what is queued before the process exits
    void stop_for_quit();

    bool steam_available() const;
    bool using_steam() const { return m_using_steam; }
    double connect_timeout_seconds() const;
    void set_pref(TransportPref pref) { m_pref = pref; }

    bool can_invite() const;
    void invite();
    bool join_lobby(std::uint64_t lobby_id);
    // the lobby a client is in for its host, 0 if none
    std::uint64_t joined_lobby() const;
    // false without Steam; otherwise a lobby event follows
    bool find_lobby_by_code(const std::string& code);
    // Steam friends in a lobby of this game, so Join can find a host without an invite
    std::vector<platform::steam::FriendInLobby> friends_in_lobbies() const;
    std::vector<net::LobbyEvent> take_lobby_events();
    // the lobby Steam passed on the command line when it launched us from an invite, once
    std::optional<std::uint64_t> take_launch_lobby();

    // build and DLCs stay unknown until Steam is up
    const core::GameIdentity& identity() const { return m_identity; }
    std::uint64_t local_steam_id() const;

  private:
    void try_steam(double now);
    void forget_steam();
    // the transport itself, or a LossyTransport over it when the ini asks for a bad connection
    core::Transport* maybe_lossy(core::Transport& inner);

    TransportPref m_pref;
    std::uint16_t m_port;
    net::EnetTransport m_enet;
    std::unique_ptr<platform::SteamCallbacks> m_callbacks;
    std::unique_ptr<net::SteamTransport> m_steam;
    std::unique_ptr<net::SteamLobby> m_lobby;
    net::MultiTransport m_multi;
    core::LossPolicy m_loss;
    std::optional<net::LossyTransport> m_lossy;
    std::optional<std::uint64_t> m_launch_lobby;
    core::GameIdentity m_identity;
    core::Every m_steam_try{2.0};
    bool m_steam_reported{};
    bool m_using_steam{};
};

} // namespace gsscoop::game
