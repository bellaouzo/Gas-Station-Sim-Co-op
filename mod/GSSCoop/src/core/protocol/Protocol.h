#pragma once
// Wire messages. Keep in sync with docs/protocol.md and bump k_protocol_version on any change.
#include "CustomerMessages.h"
#include "MsgType.h"
#include "StockMessages.h"
#include "WorldMessages.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace gsscoop::core
{

enum class EntityKind : std::uint8_t
{
    Path = 1,    // level actor: key is its object path, identical on every machine
    Placed = 2,  // spawned by the save on every machine: key is the class path, matched by position
};

enum class RejectReason : std::uint8_t
{
    Version = 1,
    MapMismatch = 2,
    Full = 3,
    GameBuild = 4,   // only when both builds are known
    ModVersion = 5,
    Kicked = 6,
    NoWorld = 7,  // the host could not read a save to send
    WrongRoom = 8,
};

// short text for the game's messages; unknown reasons get a generic one
const char* reject_reason_text(RejectReason reason);

inline constexpr std::size_t k_max_dlcs = 64;

struct GameIdentity
{
    std::string mod_version;
    std::uint32_t game_build{};       // 0 = unknown
    std::vector<std::uint32_t> dlcs;  // sorted, no duplicates, at most k_max_dlcs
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
};

enum class HelloPurpose : std::uint8_t
{
    Play = 0,
    World = 1,  // only fetch the host's save; the map isn't checked and no player joins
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
    std::string room;  // checked against the host's room code, if it set one
};

// Room codes match ignoring ASCII case and surrounding spaces. A host without one accepts any.
bool room_matches(std::string_view host_room, std::string_view client_room);

struct WelcomeMsg
{
    static constexpr MsgType k_type = MsgType::Welcome;
    PlayerId your_id{k_no_player};
    std::vector<PlayerInfo> players;  // everyone already in the session, host included
    GameIdentity host;
};

struct RejectMsg
{
    static constexpr MsgType k_type = MsgType::Reject;
    RejectReason reason{};
    std::string message;
};

struct PlayerJoinedMsg
{
    static constexpr MsgType k_type = MsgType::PlayerJoined;
    PlayerInfo player;
};

struct PlayerLeftMsg
{
    static constexpr MsgType k_type = MsgType::PlayerLeft;
    PlayerId id{k_no_player};
};

struct TransformMsg
{
    static constexpr MsgType k_type = MsgType::PlayerTransform;
    PlayerTransform transform;
};

struct EntityBindMsg
{
    static constexpr MsgType k_type = MsgType::EntityBind;
    NetId id{k_no_entity};
    EntityKind kind{EntityKind::Path};
    std::string key;
    Vec3 pos;
};

struct EntityGoneMsg
{
    static constexpr MsgType k_type = MsgType::EntityGone;
    NetId id{k_no_entity};
};

struct MoneyStateMsg
{
    static constexpr MsgType k_type = MsgType::MoneyState;
    float balance{};
};

struct MoneyDeltaMsg
{
    static constexpr MsgType k_type = MsgType::MoneyDelta;
    float delta{};
};

// The game clock as AGSSGameState.TimeStruct holds it, plus the sky's own clock, copied as-is.
struct TimeSyncMsg
{
    static constexpr MsgType k_type = MsgType::TimeSync;
    std::uint32_t days{};
    std::uint8_t hours{};
    std::uint8_t minutes{};
    float time_of_day{};
    float sky_time{};
    float sky_internal_time{};
};

// A player action the host decides (docs/protocol.md, "Actions"). Each action encodes its own args
// and reply data with ByteWriter.
using ActionId = std::uint16_t;
using RequestId = std::uint32_t;

enum class ActionStatus : std::uint8_t
{
    Accepted = 0,
    Denied = 1,         // the host's game said no (busy, out of stock, ...)
    UnknownAction = 2,  // the host has no handler for it
    BadArgs = 3,
    TimedOut = 255,     // local only: no answer arrived; never sent
};

struct ActionRequestMsg
{
    static constexpr MsgType k_type = MsgType::ActionRequest;
    RequestId request{};  // never 0, chosen by the client
    ActionId action{};    // never 0
    NetId entity{k_no_entity};
    Bytes args;
};

// Sent back to the requester only.
struct ActionResultMsg
{
    static constexpr MsgType k_type = MsgType::ActionResult;
    RequestId request{};
    ActionStatus status{ActionStatus::Accepted};
    Bytes data;
};

// Sent to every client after an accepted action that changed shared state.
struct ActionAppliedMsg
{
    static constexpr MsgType k_type = MsgType::ActionApplied;
    ActionId action{};
    NetId entity{k_no_entity};
    PlayerId by{k_no_player};
    Bytes data;
};

using Message = std::variant<HelloMsg, WelcomeMsg, RejectMsg, PlayerJoinedMsg, PlayerLeftMsg, TransformMsg,
                             EntityBindMsg, EntityGoneMsg, MoneyStateMsg, MoneyDeltaMsg, TimeSyncMsg,
                             ShelfContentsMsg, ShelfStockMsg, ShelfDeltaMsg, LockClaimMsg, LockReleaseMsg,
                             LockStateMsg, WarehouseContentsMsg, WarehouseStockMsg, WarehouseDeltaMsg,
                             ActionRequestMsg, ActionResultMsg, ActionAppliedMsg, CustomerSpawnMsg,
                             CustomerGoneMsg, AiTransformsMsg, CustomerAnimMsg,
                             CustomerMontageMsg, CustomerTaskMsg, CheckoutBasketMsg, CheckoutResultMsg,
                             WorldBeginMsg, WorldChunkMsg, WorldAckMsg>;

Bytes encode(const Message& msg);
// truncated: a string or list was too long for the wire and was cut short
Bytes encode(const Message& msg, bool& truncated);
MsgType type_of(const Message& msg);

// Returns nullopt for unknown types, truncated data, or trailing garbage.
std::optional<Message> decode(std::span<const std::uint8_t> data);

} // namespace gsscoop::core
