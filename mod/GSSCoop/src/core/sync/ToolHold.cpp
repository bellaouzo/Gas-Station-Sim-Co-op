#include "ToolHold.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>

namespace gsscoop::core
{
namespace
{

constexpr float k_deg = 3.14159265f / 180.f;

struct Axes
{
    Vec3 x, y, z;
};

// Same as Unreal's FRotationMatrix rows.
Axes axes(const Rot3& r)
{
    const float sp = std::sin(r.pitch * k_deg), cp = std::cos(r.pitch * k_deg);
    const float sy = std::sin(r.yaw * k_deg), cy = std::cos(r.yaw * k_deg);
    const float sr = std::sin(r.roll * k_deg), cr = std::cos(r.roll * k_deg);
    return {{cp * cy, cp * sy, sp},
            {sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp},
            {-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp}};
}

float dot(const Vec3& a, const Vec3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 add(const Vec3& a, const Vec3& b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

Vec3 sub(const Vec3& a, const Vec3& b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

// Same as Unreal's FMatrix::Rotator.
Rot3 from_axes(const Axes& a)
{
    Rot3 r;
    r.pitch = std::atan2(a.x.z, std::sqrt(a.x.x * a.x.x + a.x.y * a.x.y)) / k_deg;
    r.yaw = std::atan2(a.x.y, a.x.x) / k_deg;
    const Vec3 sy = axes({r.pitch, r.yaw, 0.f}).y;
    r.roll = std::atan2(dot(a.z, sy), dot(a.y, sy)) / k_deg;
    return r;
}

struct HoldEntry
{
    std::string_view name; // part of a class name
    ToolHold hold;
};

// Guesses from what the tools are, not measured on their meshes. Anything not named here is held as seen.
const HoldEntry k_holds[] = {
    {"BigTrashBag", {HoldStyle::Upright, {0.f, 0.f, -6.f}, {}, 1.f}},
    {"MoneyBag", {HoldStyle::Upright, {0.f, 0.f, -6.f}, {}, 1.f}},
    {"JerryCan", {HoldStyle::Upright, {0.f, 0.f, -6.f}, {}, 1.f}},
    {"Broom", {HoldStyle::Upright, {10.f, 0.f, 0.f}, {15.f, 0.f, 0.f}, 0.75f}},
    {"Shovel", {HoldStyle::Upright, {10.f, 0.f, 0.f}, {15.f, 0.f, 0.f}, 0.75f}},
    {"Plunger", {HoldStyle::Upright, {8.f, 0.f, 0.f}, {10.f, 0.f, 0.f}, 0.8f}},
};

std::string lower(std::string_view s)
{
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return std::tolower(c); });
    return out;
}

bool right_hand_name(const std::string& name)
{
    if (name.find("hand") == std::string::npos)
    {
        return false;
    }
    for (const char* finger : {"thumb", "index", "middle", "ring", "pinky", "finger", "twist", "ik_", "_ik"})
    {
        if (name.find(finger) != std::string::npos)
        {
            return false;
        }
    }
    if (name.find("right") != std::string::npos || name.starts_with("rhand") || name.starts_with("r_") ||
        name.starts_with("r ") || name.ends_with("_r") || name.ends_with(".r") || name.ends_with(" r"))
    {
        return true;
    }
    return name.find("_r_") != std::string::npos || name.find(" r ") != std::string::npos;
}

} // namespace

Vec3 rotate(const Rot3& rot, const Vec3& v)
{
    const Axes a = axes(rot);
    return {a.x.x * v.x + a.y.x * v.y + a.z.x * v.z, a.x.y * v.x + a.y.y * v.y + a.z.y * v.z,
            a.x.z * v.x + a.y.z * v.y + a.z.z * v.z};
}

Vec3 unrotate(const Rot3& rot, const Vec3& v)
{
    const Axes a = axes(rot);
    return {dot(a.x, v), dot(a.y, v), dot(a.z, v)};
}

Rot3 compose(const Rot3& parent, const Rot3& child)
{
    const Axes c = axes(child);
    return from_axes({rotate(parent, c.x), rotate(parent, c.y), rotate(parent, c.z)});
}

Rot3 relative(const Rot3& parent, const Rot3& world)
{
    const Axes w = axes(world);
    return from_axes({unrotate(parent, w.x), unrotate(parent, w.y), unrotate(parent, w.z)});
}

ToolHold hold_for(const std::vector<std::string>& class_names)
{
    for (const auto& entry : k_holds)
    {
        for (const auto& name : class_names)
        {
            if (name.find(entry.name) != std::string::npos)
            {
                return entry.hold;
            }
        }
    }
    return {};
}

Pose tool_root(const ToolHold& hold, const Rot3& grip, const Box& bounds, const Vec3& hand, float yaw)
{
    const Rot3 facing{0.f, yaw, 0.f};
    const Vec3 at = add(hand, rotate(facing, hold.offset));
    Pose out;
    if (hold.style == HoldStyle::AsSeen || bounds.empty())
    {
        out.rot = compose(facing, hold.style == HoldStyle::AsSeen ? compose(hold.rot, grip) : hold.rot);
        out.pos = at;
        return out;
    }
    // Stood on its longest side when that is clearly not the height.
    const Vec3 size = sub(bounds.max, bounds.min);
    Vec3 grip_at{(bounds.min.x + bounds.max.x) / 2.f, (bounds.min.y + bounds.max.y) / 2.f,
                 bounds.min.z + size.z * hold.grip_height};
    Rot3 stand;
    constexpr float k_long = 1.5f;
    if (size.x > size.z * k_long && size.x >= size.y)
    {
        stand = {90.f, 0.f, 0.f};
        grip_at = {bounds.min.x + size.x * hold.grip_height, grip_at.y, (bounds.min.z + bounds.max.z) / 2.f};
    }
    else if (size.y > size.z * k_long)
    {
        stand = {0.f, 0.f, -90.f};
        grip_at = {grip_at.x, bounds.min.y + size.y * hold.grip_height, (bounds.min.z + bounds.max.z) / 2.f};
    }
    out.rot = compose(compose(facing, hold.rot), stand);
    out.pos = sub(at, rotate(out.rot, grip_at));
    return out;
}

Pose part_pose(const Pose& root, const ToolPart& part)
{
    Pose out;
    out.pos = add(root.pos, rotate(root.rot, part.offset));
    out.rot = compose(root.rot, part.rot);
    return out;
}

int pick_hand_bone(const std::vector<std::string>& bones)
{
    constexpr std::string_view k_known[] = {
        "hand_r",       "righthand", "r_hand", "hand_right", "bip01_r_hand",       "bip001 r hand",
        "bip01 r hand", "hand.r",    "r hand", "rhand",      "mixamorig:righthand"};
    std::vector<std::string> names;
    names.reserve(bones.size());
    for (const auto& bone : bones)
    {
        names.push_back(lower(bone));
    }
    for (const auto known : k_known)
    {
        for (std::size_t i = 0; i < names.size(); ++i)
        {
            if (names[i] == known)
            {
                return static_cast<int>(i);
            }
        }
    }
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        if (right_hand_name(names[i]))
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

} // namespace gsscoop::core
