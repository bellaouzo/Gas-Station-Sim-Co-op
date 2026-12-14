#pragma once
// A client's own state, kept by the host and given back when that player returns (docs/systems/save.md,
// "Per-player records"); part of the Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"
#include "TrunkMessages.h"

#include <cmath>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

inline bool plausible_can_fuel(float fuel)
{
    return std::isfinite(fuel) && fuel >= 0.f && fuel <= 100000.f;
}

// Host: what it kept of this player, sent right after its Welcome. rejoined: it came back to the slot held
// after a lost connection; otherwise the record is from an earlier session of this world.
struct PlayerRestoreMsg
{
    static constexpr MsgType k_type = MsgType::PlayerRestore;
    static constexpr Direction k_dir = Direction::ToClient;
    bool rejoined{};
    bool has_pose{};
    Vec3 pos;
    Rot3 rot;
    std::string held_tool;          // the key item in its hands when it left; empty for none
    std::vector<std::string> tools; // key items the host saw it use
    std::vector<NetId> items;       // shared items it held, still lying where they fell
    std::vector<TrunkItem> cards;   // collectible cards it looted from trunks
    bool has_can_fuel{};
    float can_fuel{}; // in its jerry can

    static constexpr auto k_fields =
        std::tuple{&PlayerRestoreMsg::rejoined, &PlayerRestoreMsg::has_pose,  &PlayerRestoreMsg::pos,
                   &PlayerRestoreMsg::rot,      &PlayerRestoreMsg::held_tool, &PlayerRestoreMsg::tools,
                   &PlayerRestoreMsg::items,    &PlayerRestoreMsg::cards,     &PlayerRestoreMsg::has_can_fuel,
                   &PlayerRestoreMsg::can_fuel};
    bool valid() const
    {
        return (!has_pose || (plausible_pos(pos) && finite_rot(rot))) &&
               (!has_can_fuel || plausible_can_fuel(can_fuel));
    }
};

} // namespace gsscoop::core
