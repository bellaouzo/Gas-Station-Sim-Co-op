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
    NozzlePose = 63,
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
    FieldValues = 100,
    ForwardedCall = 101,
    ItemSpawn = 110,
    ItemAnnounce = 111,
    ItemUpdate = 112,
    ItemState = 113,
    ItemTransforms = 114,
    ItemGone = 115,
    BuildingLevel = 120,
    MapUnlocked = 121,
    LevelState = 122,
    DeliveryTruck = 130,
    TruckDoor = 131,
    PalletDone = 132,
    DeliveryOrder = 133,
};

} // namespace gsscoop::core
