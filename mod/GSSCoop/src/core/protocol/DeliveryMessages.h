#pragma once
// Delivery trucks, their pallet and orders placed on a client (docs/systems/orders.md); part of the Message
// variant.
#include "core/Types.h"
#include "MsgType.h"
#include "StockMessages.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

inline constexpr std::uint8_t k_truck_parked = 1; // stopped at the warehouse, doors and crate usable
inline constexpr std::uint8_t k_truck_door_left = 2;
inline constexpr std::uint8_t k_truck_door_right = 4;
inline constexpr std::uint8_t k_truck_gone = 8;
inline constexpr std::uint8_t k_truck_flags = 15;

// The host's products truck: whether it is parked, its rear doors and the goods in its crate. Truck is
// the car's id from CustomerSpawn. Sent on every change and to joiners.
struct DeliveryTruckMsg
{
    static constexpr MsgType k_type = MsgType::DeliveryTruck;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId truck{k_no_entity};
    std::uint8_t flags{};
    std::vector<ShelfItem> cargo;

    static constexpr auto k_fields =
        std::tuple{&DeliveryTruckMsg::truck, &DeliveryTruckMsg::flags, &DeliveryTruckMsg::cargo};
    bool valid() const { return truck != k_no_entity && flags <= k_truck_flags; }
};

inline constexpr std::uint8_t k_coming_products = 1;
inline constexpr std::uint8_t k_coming_fuel = 2;
inline constexpr std::uint8_t k_coming_painting = 4; // the painters' truck (PC Services, station painting)
inline constexpr std::uint8_t k_coming_garbage = 8;  // the garbage truck (PC Services, garbage collection)
inline constexpr std::uint8_t k_coming_kinds = 15;

// The delivery vehicles in the host's AIManager.ComingVehicles, queued but not spawned yet, as k_coming_*
// bits. Sent on every change and to joiners, for the clients' PC delivery status.
struct DeliveryComingMsg
{
    static constexpr MsgType k_type = MsgType::DeliveryComing;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint8_t queued{};

    static constexpr auto k_fields = std::tuple{&DeliveryComingMsg::queued};
    bool valid() const { return queued <= k_coming_kinds; }
};

// A client opened or closed a rear door of the host's truck; the host does the same.
struct TruckDoorMsg
{
    static constexpr MsgType k_type = MsgType::TruckDoor;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId truck{k_no_entity};
    std::uint8_t door{}; // 0 left, 1 right
    bool open{};

    static constexpr auto k_fields = std::tuple{&TruckDoorMsg::truck, &TruckDoorMsg::door, &TruckDoorMsg::open};
    bool valid() const { return truck != k_no_entity && door <= 1; }
};

// The pallet a client was granted is gone: dropped into its warehouse, or never made (the host takes the
// goods back).
struct PalletDoneMsg
{
    static constexpr MsgType k_type = MsgType::PalletDone;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId truck{k_no_entity};
    bool dropped{};

    static constexpr auto k_fields = std::tuple{&PalletDoneMsg::truck, &PalletDoneMsg::dropped};
    bool valid() const { return truck != k_no_entity; }
};

// Goods a client's own order left pending in its game; the client has taken them out, the host delivers them.
struct DeliveryOrderMsg
{
    static constexpr MsgType k_type = MsgType::DeliveryOrder;
    static constexpr Direction k_dir = Direction::ToHost;
    std::vector<ShelfItem> items;

    static constexpr auto k_fields = std::tuple{&DeliveryOrderMsg::items};
    bool valid() const { return !items.empty(); }
};

// A player carries a delivery pallet, or no longer does. The carrier sends it to the host, which relays it
// to everyone else with sender set; the others show a copy with that player's puppet. Unreliable while only
// the offset changes, and the last offset once more reliable (core/sync/StreamSettle.h).
struct PalletCarryMsg
{
    static constexpr MsgType k_type = MsgType::PalletCarry;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    bool carrying{};
    std::string mesh;    // the pallet's static mesh path; empty when not carrying
    Vec3 offset;         // from the carrier's pawn in its facing: x forward, y right, z up (cm)
    float yaw{};         // the pallet's yaw minus the pawn's
    std::uint32_t seq{}; // the carrier's count of its messages; an older one than the last seen is dropped

    static constexpr auto k_fields =
        std::tuple{&PalletCarryMsg::sender, &PalletCarryMsg::carrying, &PalletCarryMsg::mesh,
                   &PalletCarryMsg::offset, &PalletCarryMsg::yaw,      &PalletCarryMsg::seq};
    bool valid() const
    {
        constexpr float k_reach = 1000.f;
        const auto near = [](float v) { return std::isfinite(v) && std::abs(v) <= k_reach; };
        return mesh.size() <= 512 && near(offset.x) && near(offset.y) && near(offset.z) && near(yaw);
    }
};

} // namespace gsscoop::core
