#pragma once
// Wire messages. Keep in sync with docs/protocol.md and bump k_protocol_version on any change.
#include "ActionMessages.h"
#include "BinMessages.h"
#include "BuildingMessages.h"
#include "CarWashMessages.h"
#include "ChatMessages.h"
#include "ClockMessages.h"
#include "CollectibleMessages.h"
#include "core/Types.h"
#include "CustomerMessages.h"
#include "DecalMessages.h"
#include "DeliveryMessages.h"
#include "DigestMessages.h"
#include "EntityMessages.h"
#include "EventMessages.h"
#include "FuelMessages.h"
#include "GarageMessages.h"
#include "HammerMessages.h"
#include "ItemMessages.h"
#include "KeyPickupMessages.h"
#include "LitterMessages.h"
#include "LoanMessages.h"
#include "LotteryMessages.h"
#include "MailMessages.h"
#include "MarkerMessages.h"
#include "MessageRef.h"
#include "MirrorMessages.h"
#include "MoneyMessages.h"
#include "MsgType.h"
#include "PlacementMessages.h"
#include "PlayerMessages.h"
#include "QuestMessages.h"
#include "RegisterMessages.h"
#include "SessionMessages.h"
#include "StatMessages.h"
#include "StockMessages.h"
#include "StoryMessages.h"
#include "StyleMessages.h"
#include "ToggleMessages.h"
#include "TrunkMessages.h"
#include "UnlockMessages.h"
#include "VehicleMessages.h"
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

using MessageVariant = std::variant<
    HelloMsg, WelcomeMsg, RejectMsg, PlayerJoinedMsg, PlayerLeftMsg, GoodbyeMsg, TransformMsg, EntityBindMsg,
    EntityGoneMsg, MoneyStateMsg, MoneyDeltaMsg, MoneyPopupMsg, LoanStateMsg, TimeSyncMsg, ShelfContentsMsg,
    ShelfStockMsg, ShelfDeltaMsg, LockClaimMsg, LockReleaseMsg, LockStateMsg, NozzlePoseMsg, WarehouseContentsMsg,
    WarehouseStockMsg, WarehouseDeltaMsg, ActionRequestMsg, ActionResultMsg, ActionAppliedMsg, CustomerSpawnMsg,
    CustomerGoneMsg, AiTransformsMsg, CustomerAnimMsg, CustomerMontageMsg, CustomerTaskMsg, CheckoutBasketMsg,
    CheckoutResultMsg, WorldBeginMsg, WorldChunkMsg, WorldAckMsg, FieldValuesMsg, ForwardedCallMsg, ItemSpawnMsg,
    ItemAnnounceMsg, ItemUpdateMsg, ItemStateMsg, ItemTransformsMsg, ItemGoneMsg, BuildingLevelMsg, MapUnlockedMsg,
    LevelStateMsg, DecorationsHiddenMsg, DeliveryTruckMsg, TruckDoorMsg, PalletDoneMsg, DeliveryOrderMsg, TankLevelMsg,
    TankDeltaMsg, PalletCarryMsg, FuelOrderMsg, DeliveryComingMsg, TankerHoseMsg, WorldTogglesMsg, QuestStateMsg,
    QuestReportMsg, ChallengeStateMsg, LitterSpawnMsg, LitterGoneMsg, LitterAnnounceMsg, LitterSyncedMsg, GameEventsMsg,
    RuinStateMsg, DennisSpawnMsg, DennisGoneMsg, DennisSoundMsg, ToolCarryMsg, TrunkLootMsg, BinStateMsg, BinFillMsg,
    WallPaintMsg, WallPaintedMsg, WallSwapMsg, PieceSpawnMsg, PieceMoveMsg, PieceGoneMsg, PiecesSyncedMsg, MailReadMsg,
    MailOpenedMsg, MailListMsg, CheckoutEventMsg, CheckoutItemsMsg, FuelProgressMsg, RepairShapeMsg, RepairPosesMsg,
    StationTotalsMsg, StationChangesMsg, StatAddedMsg, StatCreditMsg, EconomyDayMsg, EconomyDayKeysMsg, EconomyAddMsg,
    RegisterWearMsg, RegisterWornMsg, RegisterTotalsMsg, RegisterCountedMsg, CarWashStateMsg, CarWashUsedMsg,
    CarWashCarMsg, UnlockTagsMsg, WorkerSpawnMsg, WorkerGoneMsg, WorkerEnergyMsg, WorkerRosterMsg, CarWashProgressMsg,
    CarWashStrokesMsg, StateDigestMsg, ResyncRequestMsg, VehicleStateMsg, CustomerMoodMsg, LotteryScreenMsg,
    GarageCarMsg, GarageCarGoneMsg, VehiclePoseMsg, DuneStageMsg, EntitiesSyncedMsg, StoryCueMsg, StoryStateMsg,
    WorldWaitMsg, VehicleFuelMsg, VehicleFuelDeltaMsg, KeyPickupTakenMsg, KeyPickupsMsg, KeyItemBoughtMsg,
    KeyItemsBoughtMsg, WashPistolMsg, RoofLevelMsg, FloorMaterialMsg, QueuePointsMsg, RegisterStyleMsg, AiSnapMsg,
    FuelTipMsg, LoanBikerMsg, ElvisSpawnMsg, ElvisGoneMsg, PlayerRestoreMsg, PlayerGestureMsg, PlayerDecalSpawnMsg,
    PlayerDecalGoneMsg, PlayerDecalAnnounceMsg, PlayerDecalsSyncedMsg, ToolPoseMsg, ThiefLootMsg, CollectiblesTakenMsg,
    PlayerMarkerMsg, MarkerClearMsg, StyleChoiceMsg, PlayerStylesMsg, ChatSayMsg, ChatLineMsg, ChatRefusedMsg,
    LitterPushMsg, RideSeatsMsg, DecalDesignBoughtMsg, DecalDesignsMsg, LevelSetMsg>;

// Copying, moving and destroying a variant this wide is slow to compile, so those are defined once in
// Message.cpp instead of in every file that holds a Message.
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

// a copy that owns the message
Message to_message(MessageRef msg);

MsgType type_of(const Message& msg);

// Returns nullopt for unknown types, truncated data, or trailing garbage.
std::optional<Message> decode(std::span<const std::uint8_t> data);

} // namespace gsscoop::core
