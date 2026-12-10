#pragma once
// Wire messages. Keep in sync with docs/protocol.md and bump k_protocol_version on any change.
#include "BinMessages.h"
#include "BuildingMessages.h"
#include "CarWashMessages.h"
#include "Checks.h"
#include "core/Types.h"
#include "CustomerMessages.h"
#include "DeliveryMessages.h"
#include "DigestMessages.h"
#include "EventMessages.h"
#include "FuelMessages.h"
#include "ItemMessages.h"
#include "LitterMessages.h"
#include "LotteryMessages.h"
#include "MailMessages.h"
#include "MirrorMessages.h"
#include "MsgType.h"
#include "PlacementMessages.h"
#include "QuestMessages.h"
#include "RegisterMessages.h"
#include "StatMessages.h"
#include "StockMessages.h"
#include "ToggleMessages.h"
#include "TrunkMessages.h"
#include "UnlockMessages.h"
#include "WallMessages.h"
#include "WatchMessages.h"
#include "WorkerMessages.h"
#include "WorldMessages.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

namespace gsscoop::core
{

enum class EntityKind : std::uint8_t
{
    Path = 1,   // level actor: key is its object path, identical on every machine
    Placed = 2, // spawned by the save on every machine: key is the class path, matched by position
};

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

struct EntityBindMsg
{
    static constexpr MsgType k_type = MsgType::EntityBind;
    NetId id{k_no_entity};
    EntityKind kind{EntityKind::Path};
    std::string key;
    Vec3 pos;

    static constexpr auto k_fields =
        std::tuple{&EntityBindMsg::id, &EntityBindMsg::kind, &EntityBindMsg::key, &EntityBindMsg::pos};
    bool valid() const { return id != k_no_entity && (kind == EntityKind::Path || kind == EntityKind::Placed); }
};

struct EntityGoneMsg
{
    static constexpr MsgType k_type = MsgType::EntityGone;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&EntityGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

struct MoneyStateMsg
{
    static constexpr MsgType k_type = MsgType::MoneyState;
    float balance{};

    static constexpr auto k_fields = std::tuple{&MoneyStateMsg::balance};
    bool valid() const { return std::isfinite(balance); }
};

struct MoneyDeltaMsg
{
    static constexpr MsgType k_type = MsgType::MoneyDelta;
    float delta{};

    static constexpr auto k_fields = std::tuple{&MoneyDeltaMsg::delta};
    bool valid() const { return std::isfinite(delta); }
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

    static constexpr auto k_fields =
        std::tuple{&TimeSyncMsg::days,        &TimeSyncMsg::hours,    &TimeSyncMsg::minutes,
                   &TimeSyncMsg::time_of_day, &TimeSyncMsg::sky_time, &TimeSyncMsg::sky_internal_time};
    bool valid() const
    {
        return hours < 24 && minutes < 60 && std::isfinite(time_of_day) && std::isfinite(sky_time) &&
               std::isfinite(sky_internal_time);
    }
};

// A player action the host decides (docs/protocol.md, "Actions"). Each action encodes its own args
// and reply data with ByteWriter.
using ActionId = std::uint16_t;
using RequestId = std::uint32_t;

enum class ActionStatus : std::uint8_t
{
    Accepted = 0,
    Denied = 1,        // the host's game said no (busy, out of stock, ...)
    UnknownAction = 2, // the host has no handler for it
    BadArgs = 3,
    TimedOut = 255, // local only: no answer arrived; never sent
};

struct ActionRequestMsg
{
    static constexpr MsgType k_type = MsgType::ActionRequest;
    RequestId request{}; // never 0, chosen by the client
    ActionId action{};   // never 0
    NetId entity{k_no_entity};
    Bytes args;

    static constexpr auto k_fields = std::tuple{&ActionRequestMsg::request, &ActionRequestMsg::action,
                                                &ActionRequestMsg::entity, &ActionRequestMsg::args};
    bool valid() const { return request != 0 && action != 0; }
};

// Sent back to the requester only.
struct ActionResultMsg
{
    static constexpr MsgType k_type = MsgType::ActionResult;
    RequestId request{};
    ActionStatus status{ActionStatus::Accepted};
    Bytes data;

    static constexpr auto k_fields =
        std::tuple{&ActionResultMsg::request, &ActionResultMsg::status, &ActionResultMsg::data};
    bool valid() const { return request != 0 && status <= ActionStatus::BadArgs; }
};

// Sent to every client after an accepted action that changed shared state.
struct ActionAppliedMsg
{
    static constexpr MsgType k_type = MsgType::ActionApplied;
    ActionId action{};
    NetId entity{k_no_entity};
    PlayerId by{k_no_player};
    Bytes data;

    static constexpr auto k_fields = std::tuple{&ActionAppliedMsg::action, &ActionAppliedMsg::entity,
                                                &ActionAppliedMsg::by, &ActionAppliedMsg::data};
    bool valid() const { return action != 0; }
};

using MessageVariant = std::variant<
    HelloMsg, WelcomeMsg, RejectMsg, PlayerJoinedMsg, PlayerLeftMsg, GoodbyeMsg, TransformMsg, EntityBindMsg,
    EntityGoneMsg, MoneyStateMsg, MoneyDeltaMsg, TimeSyncMsg, ShelfContentsMsg, ShelfStockMsg, ShelfDeltaMsg,
    LockClaimMsg, LockReleaseMsg, LockStateMsg, NozzlePoseMsg, WarehouseContentsMsg, WarehouseStockMsg,
    WarehouseDeltaMsg, ActionRequestMsg, ActionResultMsg, ActionAppliedMsg, CustomerSpawnMsg, CustomerGoneMsg,
    AiTransformsMsg, CustomerAnimMsg, CustomerMontageMsg, CustomerTaskMsg, CheckoutBasketMsg, CheckoutResultMsg,
    WorldBeginMsg, WorldChunkMsg, WorldAckMsg, FieldValuesMsg, ForwardedCallMsg, ItemSpawnMsg, ItemAnnounceMsg,
    ItemUpdateMsg, ItemStateMsg, ItemTransformsMsg, ItemGoneMsg, BuildingLevelMsg, MapUnlockedMsg, LevelStateMsg,
    DeliveryTruckMsg, TruckDoorMsg, PalletDoneMsg, DeliveryOrderMsg, TankLevelMsg, TankDeltaMsg, PalletCarryMsg,
    FuelOrderMsg, DeliveryComingMsg, TankerHoseMsg, WorldTogglesMsg, QuestStateMsg, QuestReportMsg, LitterSpawnMsg,
    LitterGoneMsg, LitterAnnounceMsg, LitterSyncedMsg, GameEventsMsg, RuinStateMsg, ToolCarryMsg, TrunkLootMsg,
    BinStateMsg, BinFillMsg, WallPaintMsg, WallPaintedMsg, PieceSpawnMsg, PieceMoveMsg, PieceGoneMsg, PiecesSyncedMsg,
    MailReadMsg, MailOpenedMsg, CheckoutEventMsg, CheckoutItemsMsg, FuelProgressMsg, StationTotalsMsg,
    StationChangesMsg, StatAddedMsg, RegisterWearMsg, RegisterWornMsg, CarWashStateMsg, CarWashUsedMsg, CarWashCarMsg,
    UnlockTagsMsg, WorkerSpawnMsg, WorkerGoneMsg, WorkerEnergyMsg, WorkerRosterMsg, CarWashProgressMsg,
    CarWashStrokesMsg, StateDigestMsg, ResyncRequestMsg, VehicleStateMsg, CustomerMoodMsg, LotteryScreenMsg>;

// Copying, moving and destroying a variant this wide is slow to compile, so those are defined once in
// Protocol.cpp instead of in every file that holds a Message.
struct Message : MessageVariant
{
    using MessageVariant::variant;
    Message() = default;
    Message(const Message& other);
    Message(Message&& other) noexcept;
    Message& operator=(const Message& other);
    Message& operator=(Message&& other) noexcept;
    ~Message();
};

Bytes encode(const Message& msg);
// truncated: a string or list was too long for the wire and was cut short
Bytes encode(const Message& msg, bool& truncated);
MsgType type_of(const Message& msg);

// Returns nullopt for unknown types, truncated data, or trailing garbage.
std::optional<Message> decode(std::span<const std::uint8_t> data);

} // namespace gsscoop::core
