#pragma once
// Key items lying in the level or bought in the PC Tools tab (docs/systems/key_pickup.md); part of the Message
// variant in Protocol.h.
#include "MsgType.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// Strings carry a u8 length and lists a u8 count.
inline constexpr std::size_t k_max_pickup_path = 255;
inline constexpr std::size_t k_max_pickups = 255;
inline constexpr std::size_t k_max_key_buys = 255;

// A PickUpItem_Base_C placed in the map, such as the tutorial's jerry can, and the key item it gives.
// Both are object paths, the same on every machine.
struct KeyPickup
{
    std::string pickup;
    std::string item;

    static constexpr auto k_fields = std::tuple{&KeyPickup::pickup, &KeyPickup::item};
    bool valid() const
    {
        return !pickup.empty() && pickup.size() <= k_max_pickup_path && !item.empty() &&
               item.size() <= k_max_pickup_path;
    }
    bool operator==(const KeyPickup&) const = default;
};

// Client: its player picked one up.
struct KeyPickupTakenMsg
{
    static constexpr MsgType k_type = MsgType::KeyPickupTaken;
    static constexpr Direction k_dir = Direction::ToHost;
    KeyPickup taken;

    static constexpr auto k_fields = std::tuple{&KeyPickupTakenMsg::taken};
    bool valid() const { return taken.valid(); }
};

// Host: every pickup someone took, on change and to joiners. Each player gets its own item once.
struct KeyPickupsMsg
{
    static constexpr MsgType k_type = MsgType::KeyPickups;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<KeyPickup> taken;

    static constexpr auto k_fields = std::tuple{&KeyPickupsMsg::taken};
    bool valid() const
    {
        return taken.size() <= k_max_pickups &&
               std::all_of(taken.begin(), taken.end(), [](const KeyPickup& p) { return p.valid(); });
    }
};

// Client: its player bought a key item (a tool) in the PC Tools tab. The item's class path.
struct KeyItemBoughtMsg
{
    static constexpr MsgType k_type = MsgType::KeyItemBought;
    static constexpr Direction k_dir = Direction::ToHost;
    std::string item;

    static constexpr auto k_fields = std::tuple{&KeyItemBoughtMsg::item};
    bool valid() const { return !item.empty() && item.size() <= k_max_pickup_path; }
};

// Host: every key item bought this session, on change and to joiners. Each player gets its own once.
struct KeyItemsBoughtMsg
{
    static constexpr MsgType k_type = MsgType::KeyItemsBought;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<std::string> items;

    static constexpr auto k_fields = std::tuple{&KeyItemsBoughtMsg::items};
    bool valid() const
    {
        return items.size() <= k_max_key_buys && std::all_of(items.begin(), items.end(), [](const std::string& i) {
                   return !i.empty() && i.size() <= k_max_pickup_path;
               });
    }
};

} // namespace gsscoop::core
