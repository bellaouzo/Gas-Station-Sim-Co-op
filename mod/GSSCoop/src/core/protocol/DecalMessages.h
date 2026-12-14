#pragma once
// Stickers the airbrush (DecalSprayingTool) puts on the station and the designs bought for it
// (docs/systems/tools.md); part of the Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// An FTransform as the game keeps it: rotation as a quaternion, then translation and scale.
struct DecalTransform
{
    float qx{};
    float qy{};
    float qz{};
    float qw{1.f};
    Vec3 pos;
    Vec3 scale{1.f, 1.f, 1.f};

    static constexpr auto k_fields = std::tuple{&DecalTransform::qx, &DecalTransform::qy,  &DecalTransform::qz,
                                                &DecalTransform::qw, &DecalTransform::pos, &DecalTransform::scale};
    bool valid() const
    {
        const auto bounded = [](float v) { return std::isfinite(v) && std::abs(v) <= 1000.f; };
        return bounded(qx) && bounded(qy) && bounded(qz) && bounded(qw) && plausible_pos(pos) && bounded(scale.x) &&
               bounded(scale.y) && bounded(scale.z);
    }
};

struct DecalColour
{
    float r{1.f};
    float g{1.f};
    float b{1.f};
    float a{1.f};

    static constexpr auto k_fields = std::tuple{&DecalColour::r, &DecalColour::g, &DecalColour::b, &DecalColour::a};
    bool valid() const { return std::isfinite(r) && std::isfinite(g) && std::isfinite(b) && std::isfinite(a); }
};

// One sticker, field for field what the game's save keeps of it (FSavedPlayerDecals).
struct PlayerDecalLook
{
    std::string decal_class;
    DecalTransform actor;
    DecalTransform component; // the decal component, relative to the actor
    std::int32_t sort_order{};
    std::string text; // a text sticker's words
    DecalColour colour1;
    DecalColour colour2;
    DecalColour colour3;
    Vec3 wall; // WallLocation
    bool loaded{};
    bool cleaned{};

    static constexpr auto k_fields =
        std::tuple{&PlayerDecalLook::decal_class, &PlayerDecalLook::actor,   &PlayerDecalLook::component,
                   &PlayerDecalLook::sort_order,  &PlayerDecalLook::text,    &PlayerDecalLook::colour1,
                   &PlayerDecalLook::colour2,     &PlayerDecalLook::colour3, &PlayerDecalLook::wall,
                   &PlayerDecalLook::loaded,      &PlayerDecalLook::cleaned};
    bool valid() const
    {
        return !decal_class.empty() && actor.valid() && component.valid() && colour1.valid() && colour2.valid() &&
               colour3.valid() && plausible_pos(wall);
    }
};

// Host: a sticker everyone should have. token answers a client's PlayerDecalAnnounce, else 0.
struct PlayerDecalSpawnMsg
{
    static constexpr MsgType k_type = MsgType::PlayerDecalSpawn;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::uint32_t token{};
    PlayerDecalLook look;

    static constexpr auto k_fields =
        std::tuple{&PlayerDecalSpawnMsg::id, &PlayerDecalSpawnMsg::token, &PlayerDecalSpawnMsg::look};
    bool valid() const { return id != k_no_entity && look.valid(); }
};

// Host: the sticker was removed.
struct PlayerDecalGoneMsg
{
    static constexpr MsgType k_type = MsgType::PlayerDecalGone;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&PlayerDecalGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

// Client: a sticker its own player sprayed, which the host has no id for yet.
struct PlayerDecalAnnounceMsg
{
    static constexpr MsgType k_type = MsgType::PlayerDecalAnnounce;
    static constexpr Direction k_dir = Direction::ToHost;
    std::uint32_t token{};
    PlayerDecalLook look;

    static constexpr auto k_fields = std::tuple{&PlayerDecalAnnounceMsg::token, &PlayerDecalAnnounceMsg::look};
    bool valid() const { return token != 0 && look.valid(); }
};

// Host, to a joining player after its PlayerDecalSpawn snapshot: its own stickers still unmatched go.
struct PlayerDecalsSyncedMsg
{
    static constexpr MsgType k_type = MsgType::PlayerDecalsSynced;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint32_t count{};

    static constexpr auto k_fields = std::tuple{&PlayerDecalsSyncedMsg::count};
};

// The airbrush picker's designs a player bought (FSavedFavouritePlayerDecals): the data table row name and
// its EDecalUnlockType. Lists carry a u8 count.
inline constexpr std::size_t k_max_design_name = 128;
inline constexpr std::size_t k_max_decal_designs = 255;
inline constexpr std::uint8_t k_decal_unlock_types = 31;

struct DecalDesign
{
    std::string name;
    std::uint8_t type{};

    static constexpr auto k_fields = std::tuple{&DecalDesign::name, &DecalDesign::type};
    bool valid() const { return !name.empty() && name.size() <= k_max_design_name && type < k_decal_unlock_types; }
    bool operator==(const DecalDesign&) const = default;
};

// Client: its player bought a design in the picker. The price went through the wallet already.
struct DecalDesignBoughtMsg
{
    static constexpr MsgType k_type = MsgType::DecalDesignBought;
    static constexpr Direction k_dir = Direction::ToHost;
    DecalDesign design;

    static constexpr auto k_fields = std::tuple{&DecalDesignBoughtMsg::design};
    bool valid() const { return design.valid(); }
};

// Host: every design bought this session, on change and to joiners. Each machine adds the ones it lacks.
struct DecalDesignsMsg
{
    static constexpr MsgType k_type = MsgType::DecalDesigns;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<DecalDesign> designs;

    static constexpr auto k_fields = std::tuple{&DecalDesignsMsg::designs};
    bool valid() const
    {
        return designs.size() <= k_max_decal_designs &&
               std::all_of(designs.begin(), designs.end(), [](const DecalDesign& d) { return d.valid(); });
    }
};

} // namespace gsscoop::core
