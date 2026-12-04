#pragma once
// Where a tool copy sits in a puppet's hand (docs/systems/interaction.md, "Tools in hand"), and the rotator
// maths behind it. Rotators follow Unreal: x forward, y right, z up, degrees.
#include "core/protocol/Protocol.h"
#include "core/Types.h"

#include <cstdint>
#include <string>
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

struct ToolHold
{
    HoldStyle style{HoldStyle::AsSeen};
    Vec3 offset;            // from the hand, in the puppet's facing
    Rot3 rot;               // extra turn, in the puppet's facing
    float grip_height{1.f}; // Upright only
};

// The hold for the first table entry naming one of the tool's classes (Blueprint or native, no path).
ToolHold hold_for(const std::vector<std::string>& class_names);

// The tool root's world pose for a puppet facing yaw with its hand at hand.
Pose tool_root(const ToolHold& hold, const Rot3& grip, const Box& bounds, const Vec3& hand, float yaw);
// A part's world pose from its root.
Pose part_pose(const Pose& root, const ToolPart& part);

// The index of the right hand among a skeleton's bone names, or -1.
int pick_hand_bone(const std::vector<std::string>& bones);

} // namespace gsscoop::core
