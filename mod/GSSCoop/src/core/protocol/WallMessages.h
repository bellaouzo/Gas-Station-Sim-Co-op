#pragma once
// Wall paint (docs/systems/maintenance.md, "Implemented: wall paint"); part of the Message variant.
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <tuple>

namespace gsscoop::core
{

inline constexpr std::uint8_t k_wall_sides = 2;        // EWallSide: Front, Back
inline constexpr std::uint8_t k_wall_colour_types = 3; // EColorType: BASIC, METALIC, WALLPAPER
inline constexpr std::uint8_t k_wallpaper_type = 2;
inline constexpr float k_max_wall_durability = 1'000'000.f;
inline constexpr float k_max_wall_colour = 1'000.f;

// One side of a wall as FWallMaterialStruct holds it. wallpaper is the material path for WALLPAPER.
struct WallPaint
{
    float current{};
    float max{};
    float r{};
    float g{};
    float b{};
    float a{1.f};
    std::uint8_t type{};
    std::string wallpaper;

    static constexpr auto k_fields =
        std::tuple{&WallPaint::current, &WallPaint::max, &WallPaint::r,    &WallPaint::g,
                   &WallPaint::b,       &WallPaint::a,   &WallPaint::type, &WallPaint::wallpaper};
    bool valid() const
    {
        const auto durability = [](float v) { return std::isfinite(v) && v >= 0.f && v <= k_max_wall_durability; };
        const auto colour = [](float v) { return std::isfinite(v) && std::abs(v) <= k_max_wall_colour; };
        return durability(current) && durability(max) && colour(r) && colour(g) && colour(b) && colour(a) &&
               type < k_wall_colour_types;
    }
};

// Host: one side of a wall, on change and to joiners.
struct WallPaintMsg
{
    static constexpr MsgType k_type = MsgType::WallPaint;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId wall{k_no_entity};
    std::uint8_t side{};
    WallPaint paint;

    static constexpr auto k_fields = std::tuple{&WallPaintMsg::wall, &WallPaintMsg::side, &WallPaintMsg::paint};
    bool valid() const { return wall != k_no_entity && side < k_wall_sides; }
};

// Client: its player painted one side of a wall.
struct WallPaintedMsg
{
    static constexpr MsgType k_type = MsgType::WallPainted;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId wall{k_no_entity};
    std::uint8_t side{};
    WallPaint paint;

    static constexpr auto k_fields = std::tuple{&WallPaintedMsg::wall, &WallPaintedMsg::side, &WallPaintedMsg::paint};
    bool valid() const { return wall != k_no_entity && side < k_wall_sides; }
};

} // namespace gsscoop::core
