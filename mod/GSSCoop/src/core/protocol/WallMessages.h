#pragma once
// Wall paint (docs/systems/maintenance.md, "Implemented: wall paint") and walls changed with the hammer
// (docs/systems/building.md); part of the Message variant.
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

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

// One side's paint as a changed wall starts with it.
struct WallSidePaint
{
    std::uint8_t side{};
    WallPaint paint;

    static constexpr auto k_fields = std::tuple{&WallSidePaint::side, &WallSidePaint::paint};
    bool valid() const { return side < k_wall_sides && paint.valid(); }
};

// An object path such as "/Game/Meshes/SM_Wall.SM_Wall"; never a native class.
inline bool plausible_asset_path(const std::string& path)
{
    return path.size() > 3 && path.front() == '/' && !path.starts_with("/Script/") &&
           path.find('.') != std::string::npos && path.find("..") == std::string::npos;
}

// What the hammer changes in a wall's place, as the save keeps it (FSavedWallInfo): the part's class, its
// mesh and its two materials. sides is the paint it starts with.
struct WallLook
{
    std::string part_class;
    std::string mesh;
    std::string material0;
    std::string material1;
    std::vector<WallSidePaint> sides;

    static constexpr auto k_fields = std::tuple{&WallLook::part_class, &WallLook::mesh, &WallLook::material0,
                                                &WallLook::material1, &WallLook::sides};
    bool valid() const
    {
        const auto material = [](const std::string& m) { return m.empty() || plausible_asset_path(m); };
        return plausible_asset_path(part_class) && plausible_asset_path(mesh) && material(material0) &&
               material(material1) && sides.size() <= k_wall_sides;
    }
};

// Host: a wall changed with the hammer, and every changed wall to a joining player. slot is the path of the
// wall the level put there, which the new part keeps as its OriginalPathName.
struct WallSwapMsg
{
    static constexpr MsgType k_type = MsgType::WallSwap;
    static constexpr Direction k_dir = Direction::ToClient;
    std::string slot;
    WallLook look;

    static constexpr auto k_fields = std::tuple{&WallSwapMsg::slot, &WallSwapMsg::look};
    bool valid() const { return slot.size() > 3 && slot.front() == '/' && look.valid(); }
};

} // namespace gsscoop::core
