#pragma once
// What lies in the trunks of the host's customer cars (docs/systems/customers.md, "Implemented: trunk loot");
// part of the Message variant.
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

inline constexpr float k_max_trunk_money = 1'000'000.f;
inline constexpr std::int32_t k_max_lock_value = 1000;

// An item or collectible card class and how many.
struct TrunkItem
{
    std::string item_class;
    std::int32_t amount{};

    static constexpr auto k_fields = std::tuple{&TrunkItem::item_class, &TrunkItem::amount};
    bool valid() const { return !item_class.empty() && amount > 0; }
    bool operator==(const TrunkItem&) const = default;
};

// Host: one car's trunk. Sent once the car is announced, on every change and to joiners. The mask values are
// ABackMask's, the lock values its BP_LockComponent's.
struct TrunkLootMsg
{
    static constexpr MsgType k_type = MsgType::TrunkLoot;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId vehicle{k_no_entity};
    std::int32_t mask_difficulty{};
    std::int32_t mask_picks{};
    std::int32_t lock_difficulty{};
    std::int32_t lock_picks{};
    bool locked{};
    bool looted{}; // someone took the loot; nothing is left in it
    float money{};
    std::vector<TrunkItem> items;
    std::vector<TrunkItem> cards;

    static constexpr auto k_fields = std::tuple{&TrunkLootMsg::vehicle,    &TrunkLootMsg::mask_difficulty,
                                                &TrunkLootMsg::mask_picks, &TrunkLootMsg::lock_difficulty,
                                                &TrunkLootMsg::lock_picks, &TrunkLootMsg::locked,
                                                &TrunkLootMsg::looted,     &TrunkLootMsg::money,
                                                &TrunkLootMsg::items,      &TrunkLootMsg::cards};
    bool valid() const
    {
        const auto in_range = [](std::int32_t v) { return v >= -1 && v <= k_max_lock_value; };
        return vehicle != k_no_entity && std::isfinite(money) && money >= 0.f && money <= k_max_trunk_money &&
               in_range(mask_difficulty) && in_range(mask_picks) && in_range(lock_difficulty) && in_range(lock_picks);
    }
    bool operator==(const TrunkLootMsg&) const = default;
};

} // namespace gsscoop::core
