#pragma once
// Roofs, floors and register queue points changed with the hammer (docs/systems/building.md); part of the
// Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"
#include "WallMessages.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// The floors the hammer repaints, by the actor tag the game looks for: GasStationFloor, ToiletFloor.
inline constexpr std::uint8_t k_floor_kinds = 2;
inline constexpr std::size_t k_max_queue_points = 64;

// Host: the gas station's roof sublevel (ACentralShop.RoofLevelName), on a hammer change and to joiners.
struct RoofLevelMsg
{
    static constexpr MsgType k_type = MsgType::RoofLevel;
    static constexpr Direction k_dir = Direction::ToClient;
    std::string level;

    static constexpr auto k_fields = std::tuple{&RoofLevelMsg::level};
    bool valid() const { return !level.empty() && level.size() <= 128 && level.find('/') == std::string::npos; }
};

// Host: the material on one kind of floor, on a hammer change and to joiners.
struct FloorMaterialMsg
{
    static constexpr MsgType k_type = MsgType::FloorMaterial;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint8_t kind{};
    std::string material;

    static constexpr auto k_fields = std::tuple{&FloorMaterialMsg::kind, &FloorMaterialMsg::material};
    bool valid() const { return kind < k_floor_kinds && plausible_asset_path(material); }
};

// Where one queue arrow of a register stands, in world space.
struct QueuePoint
{
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields = std::tuple{&QueuePoint::pos, &QueuePoint::rot};
    bool valid() const { return plausible_pos(pos) && finite_rot(rot); }
};

// Host: a register's queue points in order (its Waypoints), on a hammer change and to joiners.
struct QueuePointsMsg
{
    static constexpr MsgType k_type = MsgType::QueuePoints;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId cash_desk{k_no_entity};
    std::vector<QueuePoint> points;

    static constexpr auto k_fields = std::tuple{&QueuePointsMsg::cash_desk, &QueuePointsMsg::points};
    bool valid() const { return cash_desk != k_no_entity && !points.empty() && points.size() <= k_max_queue_points; }
};

} // namespace gsscoop::core
