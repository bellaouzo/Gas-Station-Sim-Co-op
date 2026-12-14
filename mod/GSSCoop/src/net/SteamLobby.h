#pragma once
// A friends-only Steam lobby that carries the host's Steam ID, so friends can join through invites and
// "Join game" instead of typing an address. Game thread only.
#include "platform/steam/SteamTypes.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace gsscoop::platform
{
class SteamCallbacks;
}

namespace gsscoop::net
{

namespace lobby_ev
{
struct Hosting
{
    std::uint64_t lobby_id;
};
struct HostFailed
{
    std::string reason;
};
struct JoinReady
{
    std::uint64_t host_steam_id;
    std::uint64_t lobby_id;
    std::string room;
};
struct JoinFailed
{
    std::string reason;
    bool gone{}; // Steam says the lobby no longer exists
};
struct InviteAccepted
{
    std::uint64_t lobby_id;
}; // the player accepted an invite or clicked "Join game"
// The host left the lobby we joined: it stopped hosting, closed the game, crashed or went offline.
struct HostLeft
{
    std::uint64_t lobby_id;
};
} // namespace lobby_ev

using LobbyEvent = std::variant<lobby_ev::Hosting, lobby_ev::HostFailed, lobby_ev::JoinReady, lobby_ev::JoinFailed,
                                lobby_ev::InviteAccepted, lobby_ev::HostLeft>;

class SteamLobby
{
  public:
    explicit SteamLobby(platform::SteamCallbacks& callbacks);
    ~SteamLobby(); // calls leave()

    SteamLobby(const SteamLobby&) = delete;
    SteamLobby& operator=(const SteamLobby&) = delete;

    static constexpr const char* k_proto_key = "gsscoop_proto";
    static constexpr const char* k_mod_key = "gsscoop_mod";
    static constexpr const char* k_host_key = "host";
    static constexpr const char* k_room_key = "gsscoop_room"; // friends only, so the room code can ride along
    static constexpr const char* k_code_key = "gsscoop_code"; // public lobbies: room_code_key of the code
    static constexpr std::string_view k_connect_arg = "+gsscoop_lobby";

    // false if Steam could not start the request; otherwise Hosting or HostFailed follows. by_code makes
    // a public lobby that a search for the room code finds, tagged with a hash rather than the code.
    bool create(int max_members, std::string room, bool by_code);
    // false if Steam could not start the request; otherwise JoinReady or JoinFailed follows
    bool join(std::uint64_t lobby_id);
    // Looks for a lobby hosted with this room code and joins it. False if Steam could not start the
    // search; otherwise JoinReady (carrying the code) or JoinFailed follows.
    bool find(std::string code);
    void invite() const;
    // leaves any lobby, cancels a pending create or join, and clears rich presence
    void leave();

    std::uint64_t lobby_id() const { return m_lobby; }
    bool hosting() const { return m_hosting; }
    // the host of the lobby we joined, 0 when hosting or in none
    std::uint64_t joined_host() const { return m_hosting ? 0 : m_host; }
    std::vector<LobbyEvent> take_events();

    // "+connect_lobby <id>" is what Steam adds when it launches the game from a lobby invite
    static std::optional<std::uint64_t> lobby_from_command_line(std::wstring_view command_line);
    static std::optional<std::uint64_t> lobby_from_connect_string(std::string_view connect);
    // JoinReady or JoinFailed for a lobby Steam answered with response, given its lobby data
    static LobbyEvent judge_join(std::uint64_t lobby_id, std::uint32_t response, std::string_view proto,
                                 std::string_view host, std::uint64_t owner, std::string_view room,
                                 std::string_view host_mod = {});
    // whether a member change in joined_lobby means its host is gone
    static bool host_left(const platform::steam::LobbyChatUpdate& update, std::uint64_t joined_lobby,
                          std::uint64_t host);

    void on_lobby_created(const platform::steam::LobbyCreated& created, bool io_failure);
    void on_lobby_entered(const platform::steam::LobbyEnter& enter, bool io_failure);
    void on_lobby_list(const platform::steam::LobbyMatchList& list, bool io_failure);
    void on_invite(std::uint64_t lobby_id);
    void on_rich_presence_join(std::string_view connect);
    void on_member_change(const platform::steam::LobbyChatUpdate& update);

  private:
    void publish(std::uint64_t lobby_id);

    platform::SteamCallbacks& m_callbacks;
    int m_invite_handle{};
    int m_presence_handle{};
    int m_member_handle{};

    std::uint64_t m_lobby{};
    std::uint64_t m_host{}; // joined lobbies only
    std::string m_room;
    bool m_by_code{};
    std::string m_searching; // the code a lobby search is running for
    std::string m_join_room; // the code typed for the lobby being joined, which public lobbies don't carry
    bool m_hosting{};
    bool m_creating{};
    std::uint64_t m_joining{};
    platform::steam::SteamApiCall m_pending_call{};
    std::vector<LobbyEvent> m_events;
};

} // namespace gsscoop::net
