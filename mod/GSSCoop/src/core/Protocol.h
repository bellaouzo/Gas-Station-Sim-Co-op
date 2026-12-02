#pragma once
// Wire messages. Keep in sync with docs/protocol.md and bump k_protocol_version on any change.
#include "Types.h"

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
};

struct PlayerInfo
{
    PlayerId id{k_no_player};
    std::string name;
};

struct HelloMsg
{
    std::uint16_t protocol_version{};
    std::string name;
    std::string map;
};

struct WelcomeMsg
{
    PlayerId your_id{k_no_player};
    std::vector<PlayerInfo> players;  // everyone already in the session, host included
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

// One overridden parameter of the car's paint material (the game picks a random colour per car).
struct PaintColor
{
    std::string name;
    float r{}, g{}, b{}, a{};
};

struct PaintScalar
{
    std::string name;
    float value{};
};

// A customer the host spawned, with its car if it came in one. Classes are class paths, e.g.
// "/Game/.../Customer_NBM_FE_16.Customer_NBM_FE_16_C".
struct CustomerSpawnMsg
{
    NetId id{k_no_entity};
    NetId vehicle{k_no_entity};  // k_no_entity = walked in, or the car is already gone
    std::string character_class;
    std::string vehicle_class;
    Vec3 pos;
    Rot3 rot;
    Vec3 vehicle_pos;
    Rot3 vehicle_rot;
    std::vector<PaintColor> paint_colors;  // empty when there is no car
    std::vector<PaintScalar> paint_scalars;
};

// A customer or a customer's car no longer exists on the host.
struct CustomerGoneMsg
{
    NetId id{k_no_entity};
};

inline constexpr std::uint8_t k_pose_hidden = 1;  // the host hides the actor (a customer inside a car)

struct AiPose
{
    NetId id{k_no_entity};
    Vec3 pos;
    Rot3 rot;
    std::uint8_t flags{};
};

enum class CustomerAnimKind : std::uint8_t
{
    Action = 1,  // OnStartActionAnim: paying, thanking, angry, ...
    Dialog = 2,  // OnStartDialogAnim: talking head
};

// A one-off animation the host's customer started; the client plays the same on its replica.
struct CustomerAnimMsg
{
    NetId id{k_no_entity};
    CustomerAnimKind kind{CustomerAnimKind::Action};
    std::int32_t anim{};
};

// Where the host's customers and their cars are, sent with the player transforms.
struct AiTransformsMsg
{
    std::uint32_t seq{};
    double time{};  // host clock, seconds
    std::vector<AiPose> poses;
};

using Message = std::variant<HelloMsg, WelcomeMsg, RejectMsg, PlayerJoinedMsg, PlayerLeftMsg, TransformMsg,
                             EntityBindMsg, EntityGoneMsg, MoneyStateMsg, MoneyDeltaMsg, TimeSyncMsg,
                             ShelfContentsMsg, ShelfStockMsg, ShelfDeltaMsg, LockClaimMsg, LockReleaseMsg,
                             LockStateMsg, WarehouseContentsMsg, WarehouseStockMsg, WarehouseDeltaMsg,
                             ActionRequestMsg, ActionResultMsg, ActionAppliedMsg, CustomerSpawnMsg,
                             CustomerGoneMsg, AiTransformsMsg, CustomerAnimMsg>;

Bytes encode(const Message& msg);

// Returns nullopt for unknown types, truncated data, or trailing garbage.
std::optional<Message> decode(std::span<const std::uint8_t> data);

} // namespace gsscoop::core
