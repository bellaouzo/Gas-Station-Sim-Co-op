#pragma once
// The first byte of every packet (docs/protocol.md). Each message struct names its own as k_type.
#include <cstdint>

namespace gsscoop::core
{

enum class MsgType : std::uint8_t
{
    Hello = 1,
    Welcome = 2,
    Reject = 3,
    PlayerJoined = 4,
    PlayerLeft = 5,
    Goodbye = 6,
    PlayerTransform = 10,
    EntityBind = 20,
    EntityGone = 21,
    EntitiesSynced = 22,
    MoneyState = 30,
    MoneyDelta = 31,
    MoneyPopup = 32,
    LoanState = 33,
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
    NozzlePose = 63,
    TankLevel = 64,
    TankDelta = 65,
    FuelOrder = 66,
    TankerHose = 67,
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
    VehicleState = 88,
    CustomerMood = 89,
    WorldBegin = 90,
    WorldChunk = 91,
    WorldAck = 92,
    WorldWait = 93,
    FieldValues = 100,
    ForwardedCall = 101,
    ItemSpawn = 110,
    ItemAnnounce = 111,
    ItemUpdate = 112,
    ItemState = 113,
    ItemTransforms = 114,
    ItemGone = 115,
    VehicleFuel = 116,
    VehicleFuelDelta = 117,
    KeyPickupTaken = 118,
    KeyPickups = 119,
    BuildingLevel = 120,
    MapUnlocked = 121,
    LevelState = 122,
    DecorationsHidden = 123,
    DeliveryTruck = 130,
    TruckDoor = 131,
    PalletDone = 132,
    DeliveryOrder = 133,
    PalletCarry = 134,
    DeliveryComing = 135,
    VehiclePose = 136,
    DuneStage = 137,
    WorldToggles = 140,
    LitterSpawn = 150,
    LitterGone = 151,
    LitterAnnounce = 152,
    LitterSynced = 153,
    GameEvents = 160,
    RuinState = 161,
    DennisSpawn = 162,
    DennisGone = 163,
    DennisSound = 164,
    QuestState = 170,
    QuestReport = 171,
    ChallengeState = 172,
    MailRead = 180,
    MailOpened = 181,
    MailList = 182,
    StoryCue = 183,
    StoryState = 184,
    KeyItemBought = 185,
    KeyItemsBought = 186,
    TrunkLoot = 190,
    ToolCarry = 200,
    BinState = 210,
    BinFill = 211,
    RegisterWear = 212,
    RegisterWorn = 213,
    CarWashState = 214,
    CarWashUsed = 215,
    CarWashCar = 216,
    UnlockTags = 217,
    WorkerSpawn = 218,
    WorkerGone = 219,
    WorkerEnergy = 225,
    LotteryScreen = 226,
    GarageCar = 227,
    GarageCarGone = 228,
    WashPistol = 229,
    WorkerRoster = 220,
    CarWashProgress = 221,
    CarWashStrokes = 222,
    RegisterTotals = 223,
    RegisterCounted = 224,
    WallPaint = 230,
    WallPainted = 231,
    WallSwap = 232,
    PieceSpawn = 240,
    PieceMove = 241,
    PieceGone = 242,
    PiecesSynced = 243,
    CheckoutEvent = 244,
    CheckoutItems = 245,
    FuelProgress = 246,
    RepairShape = 247,
    RepairPoses = 248,
    StatCredit = 249,
    StationTotals = 250,
    StationChanges = 251,
    StatAdded = 252,
    StateDigest = 253,
    ResyncRequest = 254,
};

// Which way a message travels. Each routed message names its own as k_dir; the ones without are the session's.
enum class Direction : std::uint8_t
{
    None,     // the session's own; never routed
    ToHost,   // sent by a client; only the host takes it
    ToClient, // sent by the host; only a client takes it
    Both,
};

template <class M> constexpr Direction direction_of()
{
    if constexpr (requires { M::k_dir; })
    {
        return M::k_dir;
    }
    else
    {
        return Direction::None;
    }
}

} // namespace gsscoop::core
