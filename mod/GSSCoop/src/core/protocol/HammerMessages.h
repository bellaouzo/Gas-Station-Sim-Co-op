#pragma once
// Roofs, floors, register queue points and register styles changed with the hammer
// (docs/systems/building.md); part of the Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"
#include "WallMessages.h"

#include <cmath>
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
// CashShop_BP's LoadCashAndColor knows three counters: SM_Counter, SM_cashdesk_L1, SM_cashdesk_L2.
inline constexpr std::int32_t k_register_meshes = 3;
// The menu's colours are 0 to 1; anything far past that is garbage.
inline constexpr float k_max_register_color = 16.f;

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

// A register's counter model and its colour, as the hammer's cash desk menu confirms them and the save
// keeps them (ACashShop.CurrentCashMeshIndex, CurrentCashColor).
struct RegisterStyle
{
    std::int32_t mesh{};
    float r{};
    float g{};
    float b{};
    float a{};

    static constexpr auto k_fields =
        std::tuple{&RegisterStyle::mesh, &RegisterStyle::r, &RegisterStyle::g, &RegisterStyle::b, &RegisterStyle::a};
    static bool channel_ok(float c) { return std::isfinite(c) && c >= 0.f && c <= k_max_register_color; }
    bool valid() const
    {
        return mesh >= 0 && mesh < k_register_meshes && channel_ok(r) && channel_ok(g) && channel_ok(b) &&
               channel_ok(a);
    }
};

// Host: a register's style, on a hammer change and to joiners.
struct RegisterStyleMsg
{
    static constexpr MsgType k_type = MsgType::RegisterStyle;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId cash_desk{k_no_entity};
    RegisterStyle style;

    static constexpr auto k_fields = std::tuple{&RegisterStyleMsg::cash_desk, &RegisterStyleMsg::style};
    bool valid() const { return cash_desk != k_no_entity && style.valid(); }
};

} // namespace gsscoop::core
