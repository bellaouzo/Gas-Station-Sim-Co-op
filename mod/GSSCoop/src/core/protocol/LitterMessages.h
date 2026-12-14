#pragma once
// Trash items and dirt decals lying in the world (docs/systems/maintenance.md); part of the Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

inline bool plausible_scale(const Vec3& s)
{
    const auto ok = [](float v) { return std::isfinite(v) && v > 0.f && v <= 100.f; };
    return ok(s.x) && ok(s.y) && ok(s.z);
}

// Graffiti (DenisDecal_C and its children): what the game's own save keeps to make one look the same.
struct LitterDecal
{
    std::int32_t array_index{-1}; // the material pick; -1 lets the decal roll its own
    float red{1.f};               // Wall_Colour
    float green{1.f};
    float blue{1.f};
    float alpha{1.f};
    Vec3 decal_pos; // the decal component, relative to the actor
    Rot3 decal_rot;
    Vec3 decal_scale{1.f, 1.f, 1.f};
    Vec3 decal_size;
    std::int32_t sort_order{};
    bool on_wall{}; // SpawnedOnWall
    bool fake{};
    bool has_wall{};
    Vec3 wall_pos; // the wall that lists it, found by place on every machine

    static constexpr auto k_fields = std::tuple{
        &LitterDecal::array_index, &LitterDecal::red,        &LitterDecal::green,     &LitterDecal::blue,
        &LitterDecal::alpha,       &LitterDecal::decal_pos,  &LitterDecal::decal_rot, &LitterDecal::decal_scale,
        &LitterDecal::decal_size,  &LitterDecal::sort_order, &LitterDecal::on_wall,   &LitterDecal::fake,
        &LitterDecal::has_wall,    &LitterDecal::wall_pos};
    bool valid() const
    {
        const bool colour = std::isfinite(red) && std::isfinite(green) && std::isfinite(blue) && std::isfinite(alpha);
        return colour && array_index >= -1 && array_index < 1000 && plausible_pos(decal_pos) && finite_rot(decal_rot) &&
               plausible_pos(decal_scale) && plausible_pos(decal_size) && plausible_pos(wall_pos);
    }
};

// Host: a piece of trash or dirt everyone should have. token answers a client's LitterAnnounce, else 0.
struct LitterSpawnMsg
{
    static constexpr MsgType k_type = MsgType::LitterSpawn;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::string item_class;
    Vec3 pos;
    Rot3 rot;
    Vec3 scale{1.f, 1.f, 1.f};
    std::uint32_t token{};
    std::vector<LitterDecal> decal; // one for graffiti, else none

    static constexpr auto k_fields =
        std::tuple{&LitterSpawnMsg::id,    &LitterSpawnMsg::item_class, &LitterSpawnMsg::pos,  &LitterSpawnMsg::rot,
                   &LitterSpawnMsg::scale, &LitterSpawnMsg::token,      &LitterSpawnMsg::decal};
    bool valid() const
    {
        return id != k_no_entity && !item_class.empty() && plausible_pos(pos) && finite_rot(rot) &&
               plausible_scale(scale) && decal.size() <= 1 && (decal.empty() || decal.front().valid());
    }
};

// Host: it was cleaned up or destroyed.
struct LitterGoneMsg
{
    static constexpr MsgType k_type = MsgType::LitterGone;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&LitterGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

// Client: trash its own player made (a full bag out of a bin, an empty bottle) that the host has no id for.
struct LitterAnnounceMsg
{
    static constexpr MsgType k_type = MsgType::LitterAnnounce;
    static constexpr Direction k_dir = Direction::ToHost;
    std::uint32_t token{};
    std::string item_class;
    Vec3 pos;
    Rot3 rot;
    Vec3 scale{1.f, 1.f, 1.f};

    static constexpr auto k_fields =
        std::tuple{&LitterAnnounceMsg::token, &LitterAnnounceMsg::item_class, &LitterAnnounceMsg::pos,
                   &LitterAnnounceMsg::rot, &LitterAnnounceMsg::scale};
    bool valid() const
    {
        return token != 0 && !item_class.empty() && plausible_pos(pos) && finite_rot(rot) && plausible_scale(scale);
    }
};

// A named piece something knocked about (a broom), from the machine whose physics moves it, until it lies
// still. A client sends to the host, which relays it with sender set. Unreliable while it moves; the resting
// pose reliable, with rest set.
struct LitterPushMsg
{
    static constexpr MsgType k_type = MsgType::LitterPush;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    NetId id{k_no_entity};
    Vec3 pos;
    Rot3 rot;
    std::uint32_t seq{};
    bool rest{};

    static constexpr auto k_fields = std::tuple{&LitterPushMsg::sender, &LitterPushMsg::id,  &LitterPushMsg::pos,
                                                &LitterPushMsg::rot,    &LitterPushMsg::seq, &LitterPushMsg::rest};
    bool valid() const { return id != k_no_entity && seq != 0 && plausible_pos(pos) && finite_rot(rot); }
};

// Host, to a joining player after its LitterSpawn snapshot: anything of its own still unmatched goes.
struct LitterSyncedMsg
{
    static constexpr MsgType k_type = MsgType::LitterSynced;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint32_t count{};

    static constexpr auto k_fields = std::tuple{&LitterSyncedMsg::count};
};

} // namespace gsscoop::core
