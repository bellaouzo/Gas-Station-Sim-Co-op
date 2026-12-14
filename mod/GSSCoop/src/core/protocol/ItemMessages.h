#pragma once
// Products in players' hands, dropped and thrown, and the tools they hold (docs/protocol.md, "Items"); part of
// the Message variant.
#include "Checks.h"
#include "core/Bytes.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

enum class ItemPhase : std::uint8_t
{
    Held = 1,    // in its owner's hands
    Moving = 2,  // dropped or thrown; its owner simulates it until it lies still
    Resting = 3, // lying still; nobody owns it
};

inline bool valid_phase(ItemPhase phase)
{
    return phase >= ItemPhase::Held && phase <= ItemPhase::Resting;
}

// Only a resting item has no owner.
inline bool owner_fits(PlayerId owner, ItemPhase phase)
{
    return (owner == k_no_player) == (phase == ItemPhase::Resting);
}

// Host: an item everyone should have. Also sent to joining players.
struct ItemSpawnMsg
{
    static constexpr MsgType k_type = MsgType::ItemSpawn;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::string item_class;
    Vec3 pos;
    Rot3 rot;
    PlayerId owner{k_no_player};
    ItemPhase phase{ItemPhase::Resting};
    std::uint32_t token{}; // the announcing client's number for it; 0 when the host found it
    bool from_world{};     // it lay in the world at origin before: use the local copy there if there is one
    Vec3 origin;

    static constexpr auto k_fields = std::tuple{&ItemSpawnMsg::id,    &ItemSpawnMsg::item_class, &ItemSpawnMsg::pos,
                                                &ItemSpawnMsg::rot,   &ItemSpawnMsg::owner,      &ItemSpawnMsg::phase,
                                                &ItemSpawnMsg::token, &ItemSpawnMsg::from_world, &ItemSpawnMsg::origin};
    bool valid() const
    {
        return id != k_no_entity && !item_class.empty() && valid_phase(phase) && owner_fits(owner, phase) &&
               plausible_pos(pos) && finite_rot(rot) && plausible_pos(origin);
    }
};

// Client: it picked up an item the host has no id for yet (taken off a shelf, or never touched before).
struct ItemAnnounceMsg
{
    static constexpr MsgType k_type = MsgType::ItemAnnounce;
    static constexpr Direction k_dir = Direction::ToHost;
    std::uint32_t token{};
    std::string item_class;
    Vec3 pos;
    Rot3 rot;
    bool from_world{};
    Vec3 origin;

    static constexpr auto k_fields =
        std::tuple{&ItemAnnounceMsg::token, &ItemAnnounceMsg::item_class, &ItemAnnounceMsg::pos,
                   &ItemAnnounceMsg::rot,   &ItemAnnounceMsg::from_world, &ItemAnnounceMsg::origin};
    bool valid() const
    {
        return token != 0 && !item_class.empty() && plausible_pos(pos) && finite_rot(rot) && plausible_pos(origin);
    }
};

// Client: it picked up, released or put down a known item.
struct ItemUpdateMsg
{
    static constexpr MsgType k_type = MsgType::ItemUpdate;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId id{k_no_entity};
    ItemPhase phase{ItemPhase::Held};
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields =
        std::tuple{&ItemUpdateMsg::id, &ItemUpdateMsg::phase, &ItemUpdateMsg::pos, &ItemUpdateMsg::rot};
    bool valid() const { return id != k_no_entity && valid_phase(phase) && plausible_pos(pos) && finite_rot(rot); }
};

// Host: who owns an item now. refused is set only on the copy sent back to a player whose pickup lost.
struct ItemStateMsg
{
    static constexpr MsgType k_type = MsgType::ItemState;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    PlayerId owner{k_no_player};
    ItemPhase phase{ItemPhase::Resting};
    Vec3 pos;
    Rot3 rot;
    bool refused{};

    static constexpr auto k_fields = std::tuple{&ItemStateMsg::id,  &ItemStateMsg::owner, &ItemStateMsg::phase,
                                                &ItemStateMsg::pos, &ItemStateMsg::rot,   &ItemStateMsg::refused};
    bool valid() const
    {
        return id != k_no_entity && valid_phase(phase) && owner_fits(owner, phase) && plausible_pos(pos) &&
               finite_rot(rot);
    }
};

// Packed on the wire like AiPose (PosePacking.cpp), always with all three angles.
struct ItemPose
{
    NetId id{k_no_entity};
    Vec3 pos;
    Rot3 rot;

    void pack(ByteWriter& w) const;
    bool unpack(ByteReader& r);
    bool valid() const { return id != k_no_entity && plausible_pos(pos); }
};

// Where the sender's held and moving items are. A client sends it to the host, which relays it with
// sender set to that client.
struct ItemTransformsMsg
{
    static constexpr MsgType k_type = MsgType::ItemTransforms;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    std::uint32_t seq{};
    double time{}; // sender clock, seconds
    std::vector<ItemPose> poses;

    static constexpr auto k_fields = std::tuple{&ItemTransformsMsg::sender, &ItemTransformsMsg::seq,
                                                &ItemTransformsMsg::time, &ItemTransformsMsg::poses};
    bool valid() const { return plausible_time(time); }
};

// Under one ENet fragment, as with AiTransforms.
inline constexpr std::size_t k_max_item_poses = 40;

// The item no longer exists: put on a shelf, or destroyed. Client to host from its owner, host to all.
struct ItemGoneMsg
{
    static constexpr MsgType k_type = MsgType::ItemGone;
    static constexpr Direction k_dir = Direction::Both;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&ItemGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

// One mesh of a held tool, placed from the tool actor's root (cm, degrees).
struct ToolPart
{
    std::string mesh; // static or skeletal mesh path
    bool skeletal{};
    std::string anim; // skeletal only: the anim Blueprint class or the single animation playing, or empty
    Vec3 offset;
    Rot3 rot;
    Vec3 scale{1.f, 1.f, 1.f};

    static constexpr auto k_fields = std::tuple{&ToolPart::mesh,   &ToolPart::skeletal, &ToolPart::anim,
                                                &ToolPart::offset, &ToolPart::rot,      &ToolPart::scale};
    bool valid() const
    {
        constexpr float k_reach = 1000.f;
        constexpr float k_max_scale = 100.f;
        const auto near = [](float v) { return std::isfinite(v) && std::abs(v) <= k_reach; };
        const auto sized = [](float v) { return std::isfinite(v) && std::abs(v) <= k_max_scale; };
        return !mesh.empty() && mesh.size() <= 512 && anim.size() <= 512 && near(offset.x) && near(offset.y) &&
               near(offset.z) && near(rot.pitch) && near(rot.yaw) && near(rot.roll) && sized(scale.x) &&
               sized(scale.y) && sized(scale.z);
    }
};

inline constexpr std::size_t k_max_tool_parts = 4;

// The tool in a player's hands, shown as plain meshes in its puppet's hand. No tool: tool_class empty, no parts.
// Any player to the host, which relays it with sender set. Unreliable while only the pose changes, and the
// last pose once more reliable (core/sync/StreamSettle.h).
struct ToolCarryMsg
{
    static constexpr MsgType k_type = MsgType::ToolCarry;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    std::string tool_class;
    Rot3 grip; // the tool actor's rotation relative to the holder's view
    std::vector<ToolPart> parts;
    bool in_use{};       // the holder holds the use button
    std::uint8_t uses{}; // counts presses, so a click too short to be sent as in_use still shows
    std::uint32_t seq{}; // the holder's count of its messages; an older one than the last seen is dropped

    static constexpr auto k_fields =
        std::tuple{&ToolCarryMsg::sender, &ToolCarryMsg::tool_class, &ToolCarryMsg::grip, &ToolCarryMsg::parts,
                   &ToolCarryMsg::in_use, &ToolCarryMsg::uses,       &ToolCarryMsg::seq};
    bool holding() const { return !tool_class.empty(); }
    bool valid() const
    {
        const auto angle = [](float v) { return std::isfinite(v) && std::abs(v) <= 1000.f; };
        if (tool_class.size() > 512 || parts.size() > k_max_tool_parts || (!holding() && (!parts.empty() || in_use)) ||
            !angle(grip.pitch) || !angle(grip.yaw) || !angle(grip.roll))
        {
            return false;
        }
        for (const auto& part : parts)
        {
            if (!part.valid())
            {
                return false;
            }
        }
        return true;
    }
};

// Where a ToolPart sits in the tool, packed like ItemPose.
struct ToolPartPose
{
    Vec3 offset;
    Rot3 rot;

    void pack(ByteWriter& w) const;
    bool unpack(ByteReader& r);
    bool valid() const
    {
        constexpr float k_reach = 1000.f;
        return finite_vec(offset) && std::abs(offset.x) <= k_reach && std::abs(offset.y) <= k_reach &&
               std::abs(offset.z) <= k_reach;
    }
};

// A ToolCarry that only moved: the grip and where each part sits, without the class and mesh paths. shape is
// tool_shape() of the ToolCarry it belongs to; a receiver without that one drops it. Same sender and seq as
// ToolCarry, unreliable; the resting pose still comes as a reliable ToolCarry.
struct ToolPoseMsg
{
    static constexpr MsgType k_type = MsgType::ToolPose;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    std::uint32_t shape{};
    Rot3 grip;
    std::vector<ToolPartPose> parts;
    std::uint32_t seq{};

    static constexpr auto k_fields = std::tuple{&ToolPoseMsg::sender, &ToolPoseMsg::shape, &ToolPoseMsg::grip,
                                                &ToolPoseMsg::parts, &ToolPoseMsg::seq};
    bool valid() const
    {
        const auto angle = [](float v) { return std::isfinite(v) && std::abs(v) <= 1000.f; };
        return !parts.empty() && parts.size() <= k_max_tool_parts && angle(grip.pitch) && angle(grip.yaw) &&
               angle(grip.roll);
    }
};

} // namespace gsscoop::core
