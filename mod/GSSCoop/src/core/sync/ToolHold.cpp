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

// How the game's cleaning employees sweep, for each body: the older NPC one, then the newer male and female.
constexpr BodyAnim k_broom_body[] = {
    {"/Game/Assets/Characters/Animations/NPCs/Interactions/Gss_Employee_Broom_Loop_03.Gss_Employee_Broom_Loop_03",
     "/Game/Assets/Characters/Animations/NPCs/Interactions/NPC_Employee_Broom_Montage.NPC_Employee_Broom_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Animations/Employees/Cleaning/"
     "Ma_EmployeeSwipingFloor_Loop.Ma_EmployeeSwipingFloor_Loop",
     "/Game/Assets/Characters/NewBaseMesh/Animations/Employees/Cleaning/"
     "Ma_EmployeeSwippingFloor.Ma_EmployeeSwippingFloor"},
    {"/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/"
     "Fe_EmployeeSwipingFloor_Loop.Fe_EmployeeSwipingFloor_Loop",
     "/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/"
     "Fe_EmployeeSwipingFloor_Montage.Fe_EmployeeSwipingFloor_Montage"},
};

// Guesses from what the tools are, not measured on their meshes. Anything not named here is held as seen.
const HoldEntry k_holds[] = {
    {"BigTrashBag", {HoldStyle::Upright, {0.f, 0.f, -6.f}, {}, 1.f}},
    {"MoneyBag", {HoldStyle::Upright, {0.f, 0.f, -6.f}, {}, 1.f}},
    {"JerryCan", {HoldStyle::Upright, {0.f, 0.f, -6.f}, {}, 1.f}},
    {"Broom", {HoldStyle::Upright, {10.f, 0.f, 0.f}, {15.f, 0.f, 0.f}, 0.75f, true, UseMotion::Sweep, k_broom_body}},
    {"Shovel", {HoldStyle::Upright, {10.f, 0.f, 0.f}, {15.f, 0.f, 0.f}, 0.75f, true, UseMotion::Dig}},
    {"Plunger", {HoldStyle::Upright, {8.f, 0.f, 0.f}, {10.f, 0.f, 0.f}, 0.8f, true, UseMotion::Pump}},
    {"PaintBrush", {HoldStyle::AsSeen, {}, {}, 1.f, false, UseMotion::Roll}},
    {"Tool_Rag", {HoldStyle::AsSeen, {}, {}, 1.f, false, UseMotion::Wipe}},
    {"Hammer", {HoldStyle::AsSeen, {}, {}, 1.f, false, UseMotion::Hammer}},
    {"VacuumGun", {HoldStyle::AsSeen, {}, {}, 1.f, false, UseMotion::Shake}},
    {"DecalSprayingTool", {HoldStyle::AsSeen, {}, {}, 1.f, false, UseMotion::Shake}},
};

float axis_of(const Vec3& v, int axis)
{
    return axis == 0 ? v.x : axis == 1 ? v.y : v.z;
}

void set_axis(Vec3& v, int axis, float value)
{
    (axis == 0 ? v.x : axis == 1 ? v.y : v.z) = value;
}

// The turn that brings the long axis's up end (the one that isn't down) to +z.
Rot3 stand_on(int axis, int down)
{
    switch (axis)
    {
    case 0:
        return {down < 0 ? 90.f : -90.f, 0.f, 0.f};
    case 1:
        return {0.f, 0.f, down < 0 ? -90.f : 90.f};
    default:
        return down < 0 ? Rot3{} : Rot3{0.f, 0.f, 180.f};
    }
}

std::string lower(std::string_view s)
{
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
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

int long_axis(const Box& bounds)
{
    // Stood on its longest side when that is clearly not the height.
    constexpr float k_long = 1.5f;
    const Vec3 size = sub(bounds.max, bounds.min);
    if (size.x > size.z * k_long && size.x >= size.y)
    {
        return 0;
    }
    return size.y > size.z * k_long ? 1 : 2;
}

int down_end(const ToolHold& hold, const Rot3& grip, const Box& bounds, float* lean)
{
    if (lean)
    {
        *lean = 0.f;
    }
    if (hold.style != HoldStyle::Upright || !hold.far_end_down || bounds.empty())
    {
        return -1;
    }
    // In first person a long tool's working end is ahead of the eye and below it, the handle near the
    // camera. grip turns the tool's frame into the view's.
    constexpr float k_half = 0.70710678f;
    const float along = axis_of(unrotate(grip, {k_half, 0.f, -k_half}), long_axis(bounds));
    constexpr float k_clear = 0.2f;
    if (lean)
    {
        *lean = std::abs(along);
    }
    return std::abs(along) >= k_clear && along > 0.f ? 1 : -1;
}

Pose tool_root(const ToolHold& hold, const Rot3& grip, const Box& bounds, const Vec3& hand, float yaw, int down)
{
    const Rot3 facing{0.f, yaw, 0.f};
    const Vec3 at = hold_point(hold, hand, yaw);
    Pose out;
    if (hold.style == HoldStyle::AsSeen || bounds.empty())
    {
        out.rot = compose(facing, hold.style == HoldStyle::AsSeen ? compose(hold.rot, grip) : hold.rot);
        out.pos = at;
        return out;
    }
    const int axis = long_axis(bounds);
    Vec3 grip_at{(bounds.min.x + bounds.max.x) / 2.f, (bounds.min.y + bounds.max.y) / 2.f,
                 (bounds.min.z + bounds.max.z) / 2.f};
    const float low = axis_of(bounds.min, axis);
    const float high = axis_of(bounds.max, axis);
    set_axis(grip_at, axis, down < 0 ? low + (high - low) * hold.grip_height : high - (high - low) * hold.grip_height);
    out.rot = compose(compose(facing, hold.rot), stand_on(axis, down));
    out.pos = sub(at, rotate(out.rot, grip_at));
    return out;
}

Vec3 hold_point(const ToolHold& hold, const Vec3& hand, float yaw)
{
    return add(hand, rotate({0.f, yaw, 0.f}, hold.offset));
}

Pose use_motion(UseMotion motion, float t, float weight)
{
    constexpr float k_tau = 6.2831853f;
    const auto wave = [&](float hz) { return std::sin(k_tau * hz * t) * weight; };
    const auto beat = [&](float hz) { return (1.f - std::cos(k_tau * hz * t)) / 2.f * weight; };
    Pose out;
    switch (motion)
    {
    case UseMotion::Sweep:
        out.rot = {0.f, 8.f * wave(1.1f), 22.f * wave(1.1f)};
        out.pos = {0.f, 6.f * wave(1.1f), 0.f};
        break;
    case UseMotion::Dig:
        out.rot = {-20.f * wave(0.8f), 0.f, 0.f};
        out.pos = {10.f * wave(0.8f), 0.f, 0.f};
        break;
    case UseMotion::Roll:
        out.rot = {8.f * wave(0.9f), 0.f, 0.f};
        out.pos = {0.f, 0.f, 25.f * wave(0.9f)};
        break;
    case UseMotion::Wipe:
        out.rot = {0.f, 10.f * wave(1.3f), 0.f};
        out.pos = {0.f, 15.f * wave(1.3f), 0.f};
        break;
    case UseMotion::Hammer:
        out.rot = {-35.f * beat(2.2f), 0.f, 0.f};
        break;
    case UseMotion::Pump:
        out.pos = {0.f, 0.f, -12.f * beat(1.5f)};
        break;
    case UseMotion::Shake:
        out.rot = {2.5f * wave(7.f), 0.f, 0.f};
        out.pos = {-2.f * wave(7.f), 0.f, 0.f};
        break;
    case UseMotion::None:
        break;
    }
    return out;
}

Pose swing_about(const Pose& root, const Vec3& pivot, float yaw, const Pose& swing)
{
    const Rot3 facing{0.f, yaw, 0.f};
    const Vec3 arm = unrotate(facing, sub(root.pos, pivot));
    Pose out;
    out.pos = add(pivot, rotate(facing, add(swing.pos, rotate(swing.rot, arm))));
    out.rot = compose(facing, compose(swing.rot, relative(facing, root.rot)));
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
