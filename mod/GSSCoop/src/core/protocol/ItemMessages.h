#pragma once
// Products in players' hands, dropped and thrown (docs/protocol.md, "Items"); part of the Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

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

struct ItemPose
{
    NetId id{k_no_entity};
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields = std::tuple{&ItemPose::id, &ItemPose::pos, &ItemPose::rot};
    bool valid() const { return id != k_no_entity && plausible_pos(pos) && finite_rot(rot); }
};

// Where the sender's held and moving items are. A client sends it to the host, which relays it with
// sender set to that client.
struct ItemTransformsMsg
{
    static constexpr MsgType k_type = MsgType::ItemTransforms;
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
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&ItemGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

} // namespace gsscoop::core
