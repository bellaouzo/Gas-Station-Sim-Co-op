#pragma once
// Joining, leaving and player movement: the messages the session handles itself.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

enum class RejectReason : std::uint8_t
{
    Version = 1,
    MapMismatch = 2,
    Full = 3,
    GameBuild = 4, // only when both builds are known
    ModVersion = 5,
    Kicked = 6,
    NoWorld = 7, // the host could not read a save to send
    WrongRoom = 8,
};

// short text for the game's messages; unknown reasons get a generic one
const char* reject_reason_text(RejectReason reason);

enum class LeaveReason : std::uint8_t
{
    Stopped = 1,   // left the session and stayed in game
    LeftWorld = 2, // went to the main menu or loaded another save
    Quit = 3,      // closed the game
};

// what a client is told when the host leaves for this reason
const char* host_leave_text(LeaveReason reason);

inline constexpr std::size_t k_max_dlcs = 64;

struct GameIdentity
{
    std::string mod_version;
    std::uint32_t game_build{};      // 0 = unknown
    std::vector<std::uint32_t> dlcs; // sorted, no duplicates, at most k_max_dlcs
};

// sorts, drops duplicates and trims to k_max_dlcs
std::vector<std::uint32_t> normalize_dlcs(std::vector<std::uint32_t> dlcs);

struct DlcDiff
{
    std::vector<std::uint32_t> only_host;
    std::vector<std::uint32_t> only_client;

    bool empty() const { return only_host.empty() && only_client.empty(); }
};

// both lists sorted
DlcDiff diff_dlcs(const std::vector<std::uint32_t>& host, const std::vector<std::uint32_t>& client);

struct PlayerInfo
{
    PlayerId id{k_no_player};
    std::string name;

    static constexpr auto k_fields = std::tuple{&PlayerInfo::id, &PlayerInfo::name};
};

enum class HelloPurpose : std::uint8_t
{
    Play = 0,
    World = 1, // only fetch the host's save; the map isn't checked and no player joins
};

// A Hello from another protocol version decodes to the version alone, whatever its shape.
struct HelloMsg
{
    static constexpr MsgType k_type = MsgType::Hello;
    std::uint16_t protocol_version{};
    std::string name;
    std::string map;
    GameIdentity identity;
    HelloPurpose purpose{HelloPurpose::Play};
    std::string room;             // checked against the host's room code, if it set one
    std::uint64_t rejoin_token{}; // from an earlier Welcome by this host; 0 = none
    std::uint64_t player_key{};   // names this player across sessions (core::player_key); 0 = none
};

struct WelcomeMsg
{
    static constexpr MsgType k_type = MsgType::Welcome;
    PlayerId your_id{k_no_player};
    std::vector<PlayerInfo> players; // everyone already in the session, host included
    GameIdentity host;
    std::uint64_t rejoin_token{}; // sent back in Hello after a lost connection to get this id again
};

struct RejectMsg
{
    static constexpr MsgType k_type = MsgType::Reject;
    RejectReason reason{};
    std::string message;

    static constexpr auto k_fields = std::tuple{&RejectMsg::reason, &RejectMsg::message};
};

struct PlayerJoinedMsg
{
    static constexpr MsgType k_type = MsgType::PlayerJoined;
    PlayerInfo player;

    static constexpr auto k_fields = std::tuple{&PlayerJoinedMsg::player};
};

struct PlayerLeftMsg
{
    static constexpr MsgType k_type = MsgType::PlayerLeft;
    PlayerId id{k_no_player};

    static constexpr auto k_fields = std::tuple{&PlayerLeftMsg::id};
};

// Sent just before a side closes its connection on purpose, so the other side doesn't have to wait for the
// transport to notice.
struct GoodbyeMsg
{
    static constexpr MsgType k_type = MsgType::Goodbye;
    LeaveReason reason{LeaveReason::Stopped};

    static constexpr auto k_fields = std::tuple{&GoodbyeMsg::reason};
    bool valid() const { return reason >= LeaveReason::Stopped && reason <= LeaveReason::Quit; }
};

struct TransformMsg
{
    static constexpr MsgType k_type = MsgType::PlayerTransform;
    PlayerTransform transform;

    static constexpr auto k_fields = std::tuple{&TransformMsg::transform};
    bool valid() const
    {
        const auto& p = transform.pose;
        return plausible_time(transform.time) && plausible_pos(p.pos) && finite_rot(p.rot) && plausible_pos(p.vel);
    }
};

} // namespace gsscoop::core
