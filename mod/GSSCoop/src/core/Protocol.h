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

using Message = std::variant<HelloMsg, WelcomeMsg, RejectMsg, PlayerJoinedMsg, PlayerLeftMsg, TransformMsg,
                             EntityBindMsg, EntityGoneMsg, MoneyStateMsg, MoneyDeltaMsg, TimeSyncMsg,
                             ShelfContentsMsg, ShelfStockMsg, ShelfDeltaMsg, LockClaimMsg, LockReleaseMsg,
                             LockStateMsg, WarehouseContentsMsg, WarehouseStockMsg, WarehouseDeltaMsg>;

Bytes encode(const Message& msg);

// Returns nullopt for unknown types, truncated data, or trailing garbage.
std::optional<Message> decode(std::span<const std::uint8_t> data);

} // namespace gsscoop::core
