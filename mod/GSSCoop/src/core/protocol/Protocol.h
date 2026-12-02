#pragma once
// Wire messages. Keep in sync with docs/protocol.md and bump k_protocol_version on any change.
#include "CustomerMessages.h"
#include "core/Types.h"
#include "WorldMessages.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace gsscoop::core
{

enum class MsgType : std::uint8_t
{
    Hello = 1,
    Welcome = 2,
    Reject = 3,
    PlayerJoined = 4,
    PlayerLeft = 5,
    PlayerTransform = 10,
    EntityBind = 20,
    EntityGone = 21,
    MoneyState = 30,
    MoneyDelta = 31,
    TimeSync = 40,
    ShelfContents = 50,
    ShelfStock = 51,
    ShelfDelta = 52,
    WarehouseContents = 53,
    WarehouseStock = 54,
    WarehouseDelta = 55,
    LockClaim = 60,
    LockRelease = 61,
    LockState = 62,
    ActionRequest = 70,
    ActionResult = 71,
    ActionApplied = 72,
    CustomerSpawn = 80,
    CustomerGone = 81,
    AiTransforms = 82,
    CustomerAnim = 83,
    CustomerMontage = 84,
    CustomerTask = 85,
    CheckoutBasket = 86,
    CheckoutResult = 87,
    WorldBegin = 90,
    WorldChunk = 91,
    WorldAck = 92,
};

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
    std::uint16_t protocol_version{};
    std::string name;
    std::string map;
    GameIdentity identity;
    HelloPurpose purpose{HelloPurpose::Play};
};

struct WelcomeMsg
{
    PlayerId your_id{k_no_player};
    std::vector<PlayerInfo> players;  // everyone already in the session, host included
    GameIdentity host;
};

struct RejectMsg
{
    RejectReason reason{};
    std::string message;
};

struct PlayerJoinedMsg
{
    PlayerInfo player;
};

struct PlayerLeftMsg
{
    PlayerId id{k_no_player};
};

struct TransformMsg
{
    PlayerTransform transform;
};

struct EntityBindMsg
{
    NetId id{k_no_entity};
    EntityKind kind{EntityKind::Path};
    std::string key;
    Vec3 pos;
};

struct EntityGoneMsg
{
    NetId id{k_no_entity};
};

struct MoneyStateMsg
{
    float balance{};
};

struct MoneyDeltaMsg
{
    float delta{};
};

// The game clock as AGSSGameState.TimeStruct holds it, plus the sky's own clock, copied as-is.
struct TimeSyncMsg
{
    std::uint32_t days{};
    std::uint8_t hours{};
    std::uint8_t minutes{};
    float time_of_day{};
    float sky_time{};
    float sky_internal_time{};
};

// Products are named by their class path, e.g. "/Game/Blueprints/Items/Food/Food_1.Food_1_C".
struct ShelfItem
{
    std::string item;
    std::int32_t amount{};
};

// Everything on one shelf; the receiver removes whatever isn't listed.
struct ShelfContentsMsg
{
    NetId shelf{k_no_entity};
    std::vector<ShelfItem> items;
};

struct ShelfStockMsg
{
    NetId shelf{k_no_entity};
    std::string item;
    std::int32_t amount{};
};

struct ShelfDeltaMsg
{
    NetId shelf{k_no_entity};
    std::string item;
    std::int32_t delta{};
};

// The warehouse stock (the store every restock and delivery goes through); same shapes as the shelf messages.
struct WarehouseContentsMsg
{
    std::vector<ShelfItem> items;
};

struct WarehouseStockMsg
{
    std::string item;
    std::int32_t amount{};
};

struct WarehouseDeltaMsg
{
    std::string item;
    std::int32_t delta{};
};

// A station (register, pump) one player uses at a time.
struct LockClaimMsg
{
    NetId station{k_no_entity};
};

struct LockReleaseMsg
{
    NetId station{k_no_entity};
};

struct LockStateMsg
{
    NetId station{k_no_entity};
    PlayerId holder{k_no_player};  // k_no_player = free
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
    RequestId request{};  // never 0, chosen by the client
    ActionId action{};    // never 0
    NetId entity{k_no_entity};
    Bytes args;
};

// Sent back to the requester only.
struct ActionResultMsg
{
    RequestId request{};
    ActionStatus status{ActionStatus::Accepted};
    Bytes data;
};

// Sent to every client after an accepted action that changed shared state.
struct ActionAppliedMsg
{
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

// Returns nullopt for unknown types, truncated data, or trailing garbage.
std::optional<Message> decode(std::span<const std::uint8_t> data);

} // namespace gsscoop::core
