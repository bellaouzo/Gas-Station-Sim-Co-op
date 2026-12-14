#pragma once
// Shelf and warehouse stock, station locks and pump nozzles (docs/protocol.md); part of the Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// A real stock change is at most a few boxes; anything near this is garbage.
inline constexpr std::int32_t k_max_stock_delta = 100'000;

inline bool plausible_delta(std::int32_t delta)
{
    return delta != 0 && delta >= -k_max_stock_delta && delta <= k_max_stock_delta;
}

// Products are named by their class path, e.g. "/Game/Blueprints/Items/Food/Food_1.Food_1_C".
struct ShelfItem
{
    std::string item;
    std::int32_t amount{};

    static constexpr auto k_fields = std::tuple{&ShelfItem::item, &ShelfItem::amount};
    bool valid() const { return !item.empty() && amount >= 0; }
};

// Everything on one shelf; the receiver removes whatever isn't listed.
struct ShelfContentsMsg
{
    static constexpr MsgType k_type = MsgType::ShelfContents;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId shelf{k_no_entity};
    std::vector<ShelfItem> items;

    static constexpr auto k_fields = std::tuple{&ShelfContentsMsg::shelf, &ShelfContentsMsg::items};
    bool valid() const { return shelf != k_no_entity; }
};

// by and seq name the delta this count answers; k_no_player and 0 when the host changed it itself.
struct ShelfStockMsg
{
    static constexpr MsgType k_type = MsgType::ShelfStock;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId shelf{k_no_entity};
    std::string item;
    std::int32_t amount{};
    PlayerId by{k_no_player};
    std::uint32_t seq{};

    static constexpr auto k_fields = std::tuple{&ShelfStockMsg::shelf, &ShelfStockMsg::item, &ShelfStockMsg::amount,
                                                &ShelfStockMsg::by, &ShelfStockMsg::seq};
    bool valid() const { return shelf != k_no_entity && !item.empty() && amount >= 0; }
};

struct ShelfDeltaMsg
{
    static constexpr MsgType k_type = MsgType::ShelfDelta;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId shelf{k_no_entity};
    std::string item;
    std::int32_t delta{};
    std::uint32_t seq{}; // the sender's number for this change, echoed in the answer

    static constexpr auto k_fields =
        std::tuple{&ShelfDeltaMsg::shelf, &ShelfDeltaMsg::item, &ShelfDeltaMsg::delta, &ShelfDeltaMsg::seq};
    bool valid() const { return shelf != k_no_entity && !item.empty() && plausible_delta(delta); }
};

// The warehouse stock (the store every restock and delivery goes through); same shapes as the shelf messages,
// but the whole warehouse can hold more than 255 kinds of item.
struct WarehouseContentsMsg
{
    static constexpr MsgType k_type = MsgType::WarehouseContents;
    static constexpr Direction k_dir = Direction::ToClient;
    LongList<ShelfItem> items;

    static constexpr auto k_fields = std::tuple{&WarehouseContentsMsg::items};
};

struct WarehouseStockMsg
{
    static constexpr MsgType k_type = MsgType::WarehouseStock;
    static constexpr Direction k_dir = Direction::ToClient;
    std::string item;
    std::int32_t amount{};
    PlayerId by{k_no_player};
    std::uint32_t seq{};

    static constexpr auto k_fields = std::tuple{&WarehouseStockMsg::item, &WarehouseStockMsg::amount,
                                                &WarehouseStockMsg::by, &WarehouseStockMsg::seq};
    bool valid() const { return !item.empty() && amount >= 0; }
};

struct WarehouseDeltaMsg
{
    static constexpr MsgType k_type = MsgType::WarehouseDelta;
    static constexpr Direction k_dir = Direction::ToHost;
    std::string item;
    std::int32_t delta{};
    std::uint32_t seq{};

    static constexpr auto k_fields =
        std::tuple{&WarehouseDeltaMsg::item, &WarehouseDeltaMsg::delta, &WarehouseDeltaMsg::seq};
    bool valid() const { return !item.empty() && plausible_delta(delta); }
};

// A station (register, pump) one player uses at a time.
struct LockClaimMsg
{
    static constexpr MsgType k_type = MsgType::LockClaim;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId station{k_no_entity};

    static constexpr auto k_fields = std::tuple{&LockClaimMsg::station};
    bool valid() const { return station != k_no_entity; }
};

struct LockReleaseMsg
{
    static constexpr MsgType k_type = MsgType::LockRelease;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId station{k_no_entity};

    static constexpr auto k_fields = std::tuple{&LockReleaseMsg::station};
    bool valid() const { return station != k_no_entity; }
};

struct LockStateMsg
{
    static constexpr MsgType k_type = MsgType::LockState;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId station{k_no_entity};
    PlayerId holder{k_no_player}; // k_no_player = free

    static constexpr auto k_fields = std::tuple{&LockStateMsg::station, &LockStateMsg::holder};
    bool valid() const { return station != k_no_entity; }
};

// Where a pump's nozzle is while a player holds it, or held = false once it is back on the pump.
// The holder sends it to the host, which relays it to everyone else with sender set.
struct NozzlePoseMsg
{
    static constexpr MsgType k_type = MsgType::NozzlePose;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    NetId station{k_no_entity};
    std::uint32_t seq{};
    double time{}; // sender clock, seconds
    bool held{};
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields =
        std::tuple{&NozzlePoseMsg::sender, &NozzlePoseMsg::station, &NozzlePoseMsg::seq, &NozzlePoseMsg::time,
                   &NozzlePoseMsg::held,   &NozzlePoseMsg::pos,     &NozzlePoseMsg::rot};
    bool valid() const
    {
        return station != k_no_entity && seq != 0 && plausible_time(time) && plausible_pos(pos) && finite_rot(rot);
    }
};

} // namespace gsscoop::core
