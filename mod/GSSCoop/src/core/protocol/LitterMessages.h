#pragma once
// Trash items and dirt decals lying in the world (docs/systems/maintenance.md); part of the Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <tuple>

namespace gsscoop::core
{

inline bool plausible_scale(const Vec3& s)
{
    const auto ok = [](float v) { return std::isfinite(v) && v > 0.f && v <= 100.f; };
    return ok(s.x) && ok(s.y) && ok(s.z);
}

// Host: a piece of trash or dirt everyone should have. token answers a client's LitterAnnounce, else 0.
struct LitterSpawnMsg
{
    static constexpr MsgType k_type = MsgType::LitterSpawn;
    NetId id{k_no_entity};
    std::string item_class;
    Vec3 pos;
    Rot3 rot;
    Vec3 scale{1.f, 1.f, 1.f};
    std::uint32_t token{};

    static constexpr auto k_fields =
        std::tuple{&LitterSpawnMsg::id,  &LitterSpawnMsg::item_class, &LitterSpawnMsg::pos,
                   &LitterSpawnMsg::rot, &LitterSpawnMsg::scale,      &LitterSpawnMsg::token};
    bool valid() const
    {
        return id != k_no_entity && !item_class.empty() && plausible_pos(pos) && finite_rot(rot) &&
               plausible_scale(scale);
    }
};

// Host: it was cleaned up or destroyed.
struct LitterGoneMsg
{
    static constexpr MsgType k_type = MsgType::LitterGone;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&LitterGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

// Client: trash its own player made (a full bag out of a bin, an empty bottle) that the host has no id for.
struct LitterAnnounceMsg
{
    static constexpr MsgType k_type = MsgType::LitterAnnounce;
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

// Host, to a joining player after its LitterSpawn snapshot: anything of its own still unmatched goes.
struct LitterSyncedMsg
{
    static constexpr MsgType k_type = MsgType::LitterSynced;
    std::uint32_t count{};

    static constexpr auto k_fields = std::tuple{&LitterSyncedMsg::count};
};

} // namespace gsscoop::core
