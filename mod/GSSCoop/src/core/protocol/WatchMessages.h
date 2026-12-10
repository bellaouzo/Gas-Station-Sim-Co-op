#pragma once
// Another player's checkout at a register or fill-up at a pump, as the players watching it see it
// (docs/systems/shop.md, fuel.md); part of the Message variant in Protocol.h. The player doing it
// sends to the host, which relays to everyone else with sender set.
#include "Checks.h"
#include "MsgType.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

enum class CheckoutStep : std::uint8_t
{
    Begin = 1,     // the minigame runs; repeated every few seconds with every item, for late joiners
    ItemAdded = 2, // a product appeared on the belt
    ItemGone = 3,  // a product left before the end (outcome says whether it failed)
    Counters = 4,
    End = 5, // every product left the counter
};

inline constexpr std::uint8_t k_item_removed = 0;
inline constexpr std::uint8_t k_item_failed = 1;
inline constexpr std::uint16_t k_max_checkout_count = 10000;
inline constexpr std::size_t k_max_belt_items = 64;

// The register's own counters for this checkout.
struct CheckoutCounters
{
    std::uint16_t products{};
    std::uint16_t scanned{};
    std::uint16_t failed{};

    static constexpr auto k_fields =
        std::tuple{&CheckoutCounters::products, &CheckoutCounters::scanned, &CheckoutCounters::failed};
    bool valid() const
    {
        return products <= k_max_checkout_count && scanned <= k_max_checkout_count && failed <= k_max_checkout_count;
    }
    bool operator==(const CheckoutCounters&) const = default;
};

// Slot numbers a belt product for as long as it is on the counter. Product and scale only for ItemAdded.
struct CheckoutEventMsg
{
    static constexpr MsgType k_type = MsgType::CheckoutEvent;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    NetId station{k_no_entity};
    CheckoutStep step{CheckoutStep::Begin};
    std::uint16_t slot{};
    std::string product;
    float scale{1.f};
    std::uint8_t outcome{k_item_removed};
    CheckoutCounters counters;

    static constexpr auto k_fields =
        std::tuple{&CheckoutEventMsg::sender,  &CheckoutEventMsg::station, &CheckoutEventMsg::step,
                   &CheckoutEventMsg::slot,    &CheckoutEventMsg::product, &CheckoutEventMsg::scale,
                   &CheckoutEventMsg::outcome, &CheckoutEventMsg::counters};
    bool valid() const
    {
        return station != k_no_entity && step >= CheckoutStep::Begin && step <= CheckoutStep::End &&
               std::isfinite(scale) && scale > 0.f && scale <= 100.f && outcome <= k_item_failed;
    }
};

inline constexpr std::uint8_t k_belt_held = 1;   // in the player's hand
inline constexpr std::uint8_t k_belt_bagged = 2; // scanned and put down
inline constexpr std::uint8_t k_belt_hidden = 4;
inline constexpr std::uint8_t k_belt_flags = 7;

struct BeltItemPose
{
    std::uint16_t slot{};
    std::uint8_t flags{};
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields =
        std::tuple{&BeltItemPose::slot, &BeltItemPose::flags, &BeltItemPose::pos, &BeltItemPose::rot};
    bool valid() const { return flags <= k_belt_flags && plausible_pos(pos) && finite_rot(rot); }
};

// The belt products that moved since they were last sent, and each one again once a second.
struct CheckoutItemsMsg
{
    static constexpr MsgType k_type = MsgType::CheckoutItems;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    NetId station{k_no_entity};
    std::uint32_t seq{};
    double time{}; // sender clock, seconds
    std::vector<BeltItemPose> items;

    static constexpr auto k_fields =
        std::tuple{&CheckoutItemsMsg::sender, &CheckoutItemsMsg::station, &CheckoutItemsMsg::seq,
                   &CheckoutItemsMsg::time, &CheckoutItemsMsg::items};
    bool valid() const
    {
        return station != k_no_entity && seq != 0 && plausible_time(time) && items.size() <= k_max_belt_items;
    }
};

// The fuel counter of a fill-up while it runs, and once more with active = false when it ends.
struct FuelProgressMsg
{
    static constexpr MsgType k_type = MsgType::FuelProgress;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    NetId station{k_no_entity};
    std::uint32_t seq{};
    bool active{};
    float litres{};
    float target{};

    static constexpr auto k_fields =
        std::tuple{&FuelProgressMsg::sender, &FuelProgressMsg::station, &FuelProgressMsg::seq,
                   &FuelProgressMsg::active, &FuelProgressMsg::litres,  &FuelProgressMsg::target};
    bool valid() const
    {
        return station != k_no_entity && seq != 0 && plausible_litres(litres) && plausible_litres(target);
    }
};

} // namespace gsscoop::core
