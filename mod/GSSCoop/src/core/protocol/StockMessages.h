#pragma once
// Shelf and warehouse stock and station locks (docs/protocol.md); part of the Message variant.
#include "MsgType.h"
#include "core/Types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace gsscoop::core
{

// Products are named by their class path, e.g. "/Game/Blueprints/Items/Food/Food_1.Food_1_C".
struct ShelfItem
{
    std::string item;
    std::int32_t amount{};
};

// Everything on one shelf; the receiver removes whatever isn't listed.
struct ShelfContentsMsg
{
    static constexpr MsgType k_type = MsgType::ShelfContents;
    NetId shelf{k_no_entity};
    std::vector<ShelfItem> items;
};

struct ShelfStockMsg
{
    static constexpr MsgType k_type = MsgType::ShelfStock;
    NetId shelf{k_no_entity};
    std::string item;
    std::int32_t amount{};
};

struct ShelfDeltaMsg
{
    static constexpr MsgType k_type = MsgType::ShelfDelta;
    NetId shelf{k_no_entity};
    std::string item;
    std::int32_t delta{};
};

// The warehouse stock (the store every restock and delivery goes through); same shapes as the shelf messages.
struct WarehouseContentsMsg
{
    static constexpr MsgType k_type = MsgType::WarehouseContents;
    std::vector<ShelfItem> items;
};

struct WarehouseStockMsg
{
    static constexpr MsgType k_type = MsgType::WarehouseStock;
    std::string item;
    std::int32_t amount{};
};

struct WarehouseDeltaMsg
{
    static constexpr MsgType k_type = MsgType::WarehouseDelta;
    std::string item;
    std::int32_t delta{};
};

// A station (register, pump) one player uses at a time.
struct LockClaimMsg
{
    static constexpr MsgType k_type = MsgType::LockClaim;
    NetId station{k_no_entity};
};

struct LockReleaseMsg
{
    static constexpr MsgType k_type = MsgType::LockRelease;
    NetId station{k_no_entity};
};

struct LockStateMsg
{
    static constexpr MsgType k_type = MsgType::LockState;
    NetId station{k_no_entity};
    PlayerId holder{k_no_player};  // k_no_player = free
};

} // namespace gsscoop::core
