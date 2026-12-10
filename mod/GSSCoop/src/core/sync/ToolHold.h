#pragma once
// Where a tool copy sits in a puppet's hand (docs/systems/interaction.md, "Tools in hand"), and the rotator
// maths behind it. Rotators follow Unreal: x forward, y right, z up, degrees.
#include "core/protocol/ItemMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

Vec3 rotate(const Rot3& rot, const Vec3& v);
Vec3 unrotate(const Rot3& rot, const Vec3& v);
// child given in parent's frame, to the world
Rot3 compose(const Rot3& parent, const Rot3& child);
// world rotation, to parent's frame
Rot3 relative(const Rot3& parent, const Rot3& world);

// A box in the tool root's frame.
struct Box
{
    Vec3 min;
    Vec3 max;
    bool empty() const { return !(max.x > min.x && max.y > min.y && max.z > min.z); }
};

enum class HoldStyle : std::uint8_t
{
    AsSeen,  // turned the way the holder sees it in first person, the tool's root in the hand
    Upright, // long side up, held grip_height of the way up it (1 hangs it from the top)
};

// How a copy moves while its holder uses the tool.
enum class UseMotion : std::uint8_t
{
    None,
    Sweep,  // the low end swings side to side
    Dig,    // pushed forward and pulled back
    Roll,   // up and down a wall
    Wipe,   // side to side in front
    Hammer, // nods down and back
    Pump,   // pushed down and let up
    Shake,  // small fast recoil
};

struct ToolHold
{
    HoldStyle style{HoldStyle::AsSeen};
    Vec3 offset;            // from the hand, in the puppet's facing
    Rot3 rot;               // extra turn, in the puppet's facing
    float grip_height{1.f}; // Upright only
    bool far_end_down{};    // Upright only: the end ahead of and below the holder's view goes down
    UseMotion use{UseMotion::None};
    std::string_view body_anim;    // looped on the puppet's body while in use
    std::string_view body_montage; // the game's montage whose slot body_anim plays in
};

// The hold for the first table entry naming one of the tool's classes (Blueprint or native, no path).
ToolHold hold_for(const std::vector<std::string>& class_names);

// The bounds' long axis (0 x, 1 y, 2 z) that an upright hold stands on.
int long_axis(const Box& bounds);
// Upright: which end of the long axis goes down, -1 for its low end (bounds min), 1 for its high end.
// With far_end_down it is the end the holder sees ahead and below, from grip; otherwise, or when the
// grip doesn't tell, the low end. lean gets how clearly the grip told (0 to 1).
int down_end(const ToolHold& hold, const Rot3& grip, const Box& bounds, float* lean = nullptr);

// The tool root's world pose for a puppet facing yaw with its hand at hand.
Pose tool_root(const ToolHold& hold, const Rot3& grip, const Box& bounds, const Vec3& hand, float yaw, int down = -1);
// Where the hold puts the hand's grip on the tool: the point a use motion turns about.
Vec3 hold_point(const ToolHold& hold, const Vec3& hand, float yaw);
// The motion t seconds into a use, weight 0 to 1: a move and turn in the puppet's facing.
Pose use_motion(UseMotion motion, float t, float weight);
// The root moved and turned by swing (in the facing yaw) about pivot.
Pose swing_about(const Pose& root, const Vec3& pivot, float yaw, const Pose& swing);
// A part's world pose from its root.
Pose part_pose(const Pose& root, const ToolPart& part);

// The index of the right hand among a skeleton's bone names, or -1.
int pick_hand_bone(const std::vector<std::string>& bones);

} // namespace gsscoop::core
