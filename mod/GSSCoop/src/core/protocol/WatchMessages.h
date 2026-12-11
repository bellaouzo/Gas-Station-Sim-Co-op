#pragma once
// Another player's checkout at a register or fill-up at a pump, as the players watching it see it
// (docs/systems/shop.md, fuel.md); part of the Message variant in Protocol.h. The player doing it
// sends to the host, which relays to everyone else with sender set.
#include "Checks.h"
#include "ItemMessages.h"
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
    bool belt{}; // the conveyor belt runs (Shift held)

    static constexpr auto k_fields = std::tuple{&CheckoutCounters::products, &CheckoutCounters::scanned,
                                                &CheckoutCounters::failed, &CheckoutCounters::belt};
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

inline constexpr std::size_t k_max_repair_meshes = 24;
inline constexpr std::size_t k_max_repair_hidden = 16;
inline constexpr std::size_t k_max_repair_decals = 32;
inline constexpr std::uint8_t k_hidden_on_car = 255;     // HiddenPart.owner: the car itself, not one of its parts
inline constexpr std::uint8_t k_max_garage_minigame = 6; // EGarageMinigame::SPARKPLUG_CHECK
inline constexpr std::uint8_t k_garage_scratches = 2;    // EGarageMinigame::SCRATCH_REMOVER

// One mesh of a garage minigame, by slot; its offset and rotation are from the car.
struct RepairMesh
{
    std::uint8_t slot{};
    ToolPart part;

    static constexpr auto k_fields = std::tuple{&RepairMesh::slot, &RepairMesh::part};
};

// A mesh component of the car (owner k_hidden_on_car) or of one of its parts (the index in its parts list)
// that the minigame hides while it runs.
struct HiddenPart
{
    std::uint8_t owner{k_hidden_on_car};
    std::string component;

    static constexpr auto k_fields = std::tuple{&HiddenPart::owner, &HiddenPart::component};
    bool valid() const { return !component.empty() && component.size() <= 128; }
    bool operator==(const HiddenPart&) const = default;
};

// A scratch decal of the door minigame (AScratchActor), against the car. opacity is the material's Opacity,
// which the game sets to the scratch's health left.
struct RepairDecal
{
    std::uint8_t slot{};
    std::string material; // the decal material instance the scratch was given
    Vec3 offset;
    Rot3 rot;
    Vec3 scale{1.f, 1.f, 1.f};
    Vec3 size; // DecalSize
    float opacity{1.f};

    static constexpr auto k_fields =
        std::tuple{&RepairDecal::slot,  &RepairDecal::material, &RepairDecal::offset, &RepairDecal::rot,
                   &RepairDecal::scale, &RepairDecal::size,     &RepairDecal::opacity};
    bool valid() const
    {
        const auto sized = [](float v) { return std::isfinite(v) && v >= 0.f && v <= 1000.f; };
        return ToolPart{material, false, {}, offset, rot, scale}.valid() && sized(size.x) && sized(size.y) &&
               sized(size.z) && std::isfinite(opacity) && opacity >= 0.f && opacity <= 1.f;
    }
};

// Another player's garage minigame (docs/systems/garage.md, "watching"): the meshes it shows and the car
// components it hides, and the scratches of a door. Sent when it starts, when a mesh shows or goes, every few seconds
// for late joiners, and once with active false when it ends.
struct RepairShapeMsg
{
    static constexpr MsgType k_type = MsgType::RepairShape;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    NetId vehicle{k_no_entity};
    std::uint8_t part{};
    std::uint8_t kind{}; // EGarageMinigame
    bool active{};
    std::vector<RepairMesh> meshes;
    std::vector<HiddenPart> hidden;
    std::vector<RepairDecal> decals;

    static constexpr auto k_fields =
        std::tuple{&RepairShapeMsg::sender, &RepairShapeMsg::vehicle, &RepairShapeMsg::part,   &RepairShapeMsg::kind,
                   &RepairShapeMsg::active, &RepairShapeMsg::meshes,  &RepairShapeMsg::hidden, &RepairShapeMsg::decals};
    bool valid() const
    {
        return vehicle != k_no_entity && kind <= k_max_garage_minigame && meshes.size() <= k_max_repair_meshes &&
               hidden.size() <= k_max_repair_hidden && decals.size() <= k_max_repair_decals &&
               (active || (meshes.empty() && hidden.empty() && decals.empty()));
    }
};

struct RepairMeshPose
{
    std::uint8_t slot{};
    Vec3 offset;
    Rot3 rot;

    static constexpr auto k_fields = std::tuple{&RepairMeshPose::slot, &RepairMeshPose::offset, &RepairMeshPose::rot};
    bool valid() const { return ToolPart{"m", false, {}, offset, rot}.valid(); }
};

// The minigame meshes that moved since they were last sent, and each one again once a second.
struct RepairPosesMsg
{
    static constexpr MsgType k_type = MsgType::RepairPoses;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    NetId vehicle{k_no_entity};
    std::uint32_t seq{};
    double time{}; // sender clock, seconds
    std::vector<RepairMeshPose> poses;

    static constexpr auto k_fields = std::tuple{&RepairPosesMsg::sender, &RepairPosesMsg::vehicle, &RepairPosesMsg::seq,
                                                &RepairPosesMsg::time, &RepairPosesMsg::poses};
    bool valid() const
    {
        return vehicle != k_no_entity && seq != 0 && plausible_time(time) && poses.size() <= k_max_repair_meshes;
    }
};

} // namespace gsscoop::core
