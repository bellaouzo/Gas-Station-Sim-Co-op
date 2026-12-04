#pragma once
// The few Steamworks SDK 1.55 types we use, declared by hand because the SDK headers are not in the repo.
// Layouts match the Win64 SDK, which packs callback structs to 8 and identities/addresses to 1.
#include <cstddef>
#include <cstdint>

namespace gsscoop::platform::steam
{

using HSteamUser = std::int32_t;
using HSteamNetConnection = std::uint32_t;
using HSteamListenSocket = std::uint32_t;
using HSteamNetPollGroup = std::uint32_t;
using SteamApiCall = std::uint64_t;
using AppId = std::uint32_t;

inline constexpr HSteamNetConnection k_invalid_connection = 0;
inline constexpr HSteamListenSocket k_invalid_listen_socket = 0;
inline constexpr HSteamNetPollGroup k_invalid_poll_group = 0;
inline constexpr SteamApiCall k_invalid_api_call = 0;

inline constexpr int k_result_ok = 1;
inline constexpr int k_lobby_type_friends_only = 1;
inline constexpr int k_lobby_type_public = 2;
inline constexpr int k_lobby_comparison_equal = 0;
inline constexpr int k_lobby_distance_worldwide = 3;
inline constexpr std::uint32_t k_chat_room_enter_success = 1;
inline constexpr int k_rich_presence_value_max = 256;

inline constexpr int k_send_unreliable = 0;
inline constexpr int k_send_reliable = 8;

// ESteamNetConnectionEnd: 1000..1999 are ours to give meaning to
inline constexpr int k_end_app_min = 1000;

inline constexpr int k_config_send_buffer_size = 9;
inline constexpr int k_config_timeout_connected = 25;
inline constexpr int k_config_callback_connection_status_changed = 201;
inline constexpr int k_config_type_int32 = 1;
inline constexpr int k_config_type_ptr = 5;

// EChatMemberStateChange bits
inline constexpr std::uint32_t k_member_entered = 0x1;
inline constexpr std::uint32_t k_member_left = 0x2;
inline constexpr std::uint32_t k_member_disconnected = 0x4;
inline constexpr std::uint32_t k_member_kicked = 0x8;
inline constexpr std::uint32_t k_member_banned = 0x10;

enum class ConnectionState : std::int32_t
{
    None = 0,
    Connecting = 1,
    FindingRoute = 2,
    Connected = 3,
    ClosedByPeer = 4,
    ProblemDetectedLocally = 5,
};

#pragma pack(push, 1)

struct NetworkingIpAddr
{
    std::uint8_t ipv6[16];
    std::uint16_t port;
};

struct NetworkingIdentity
{
    std::int32_t type;
    std::int32_t size;
    union
    {
        std::uint64_t steam_id64;
        std::uint8_t raw[128];
    };
};

#pragma pack(pop)

#pragma pack(push, 8)

struct ConnectionInfo
{
    NetworkingIdentity identity_remote;
    std::int64_t user_data;
    HSteamListenSocket listen_socket;
    NetworkingIpAddr addr_remote;
    std::uint16_t pad1;
    std::uint32_t pop_remote;
    std::uint32_t pop_relay;
    ConnectionState state;
    std::int32_t end_reason;
    char end_debug[128];
    char description[128];
    std::int32_t flags;
    std::uint32_t reserved[63];
};

struct ConnectionStatusChanged
{
    static constexpr int k_callback_id = 1221;
    HSteamNetConnection conn;
    ConnectionInfo info;
    ConnectionState old_state;
};

// Only the leading fields are read. Messages are always allocated and released by Steam.
struct NetworkingMessage
{
    void* data;
    std::int32_t size;
    HSteamNetConnection conn;
};

// Steam fills about 120 bytes and newer SDKs add fields at the end, so leave room.
struct ConnectionRealTimeStatus
{
    ConnectionState state;
    std::int32_t ping;
    std::uint8_t rest[248];
};

struct ConfigValue
{
    std::int32_t value;
    std::int32_t data_type;
    union
    {
        std::int32_t i32;
        std::int64_t i64;
        void* ptr;
    };
};

struct LobbyCreated
{
    static constexpr int k_callback_id = 513;
    std::int32_t result;
    std::uint64_t lobby_id;
};

struct LobbyEnter
{
    static constexpr int k_callback_id = 504;
    std::uint64_t lobby_id;
    std::uint32_t chat_permissions;
    bool locked;
    std::uint32_t response;
};

struct LobbyChatUpdate
{
    static constexpr int k_callback_id = 506;
    std::uint64_t lobby_id;
    std::uint64_t user_changed;
    std::uint64_t making_change;
    std::uint32_t state_change;  // k_member_* bits
};

struct LobbyMatchList
{
    static constexpr int k_callback_id = 510;
    std::uint32_t lobbies_matching;
};

struct GameLobbyJoinRequested
{
    static constexpr int k_callback_id = 333;
    std::uint64_t lobby_id;
    std::uint64_t friend_id;
};

struct FriendGameInfo
{
    std::uint64_t game_id;  // CGameID: the app id is the low 24 bits
    std::uint32_t game_ip;
    std::uint16_t game_port;
    std::uint16_t query_port;
    std::uint64_t lobby_id;  // 0 unless the friend is in a lobby we may see
};

struct GameRichPresenceJoinRequested
{
    static constexpr int k_callback_id = 337;
    std::uint64_t friend_id;
    char connect[k_rich_presence_value_max];
};

#pragma pack(pop)

static_assert(sizeof(NetworkingIpAddr) == 18);
static_assert(sizeof(NetworkingIdentity) == 136);
static_assert(offsetof(ConnectionInfo, user_data) == 136);
static_assert(offsetof(ConnectionInfo, addr_remote) == 148);
static_assert(offsetof(ConnectionInfo, state) == 176);
static_assert(offsetof(ConnectionInfo, end_reason) == 180);
static_assert(offsetof(ConnectionInfo, end_debug) == 184);
static_assert(sizeof(ConnectionInfo) == 696);
static_assert(offsetof(ConnectionStatusChanged, info) == 8);
static_assert(offsetof(ConnectionStatusChanged, old_state) == 704);
static_assert(sizeof(ConnectionStatusChanged) == 712);
static_assert(offsetof(NetworkingMessage, conn) == 12);
static_assert(offsetof(ConnectionRealTimeStatus, ping) == 4);
static_assert(sizeof(ConfigValue) == 16);
static_assert(offsetof(LobbyCreated, lobby_id) == 8 && sizeof(LobbyCreated) == 16);
static_assert(offsetof(LobbyEnter, locked) == 12 && offsetof(LobbyEnter, response) == 16);
static_assert(sizeof(LobbyEnter) == 24);
static_assert(sizeof(GameLobbyJoinRequested) == 16);
static_assert(sizeof(LobbyMatchList) == 4);
static_assert(offsetof(LobbyChatUpdate, state_change) == 24 && sizeof(LobbyChatUpdate) == 32);
static_assert(offsetof(FriendGameInfo, lobby_id) == 16 && sizeof(FriendGameInfo) == 24);
static_assert(sizeof(GameRichPresenceJoinRequested) == 264);

} // namespace gsscoop::platform::steam
