#pragma once
// Worker messages (docs/protocol.md, "Workers"); part of the Message variant in Protocol.h.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cstdint>
#include <string>
#include <tuple>

namespace gsscoop::core
{

// The roster index when the host couldn't read it.
inline constexpr std::uint8_t k_no_roster_index = 255;

// A worker pawn (Employee_Base_C) on the host. Its poses and animations come as AiTransforms,
// CustomerAnim and CustomerMontage under the same id. The class path is the whole look.
struct WorkerSpawnMsg
{
    static constexpr MsgType k_type = MsgType::WorkerSpawn;
    NetId id{k_no_entity};
    std::string pawn_class;
    std::string name;                      // the pawn's object name, to pair it with a copy in the client's save
    std::uint8_t index{k_no_roster_index}; // place in ShiftsManager.OwnedEmployees
    bool fresh{};                          // appeared after the session began; a joiner's save can't hold it
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields =
        std::tuple{&WorkerSpawnMsg::id,    &WorkerSpawnMsg::pawn_class, &WorkerSpawnMsg::name, &WorkerSpawnMsg::index,
                   &WorkerSpawnMsg::fresh, &WorkerSpawnMsg::pos,        &WorkerSpawnMsg::rot};
    bool valid() const { return id != k_no_entity && !pawn_class.empty() && plausible_pos(pos) && finite_rot(rot); }
};

// A worker pawn no longer exists on the host (fired, or its pawn was removed).
struct WorkerGoneMsg
{
    static constexpr MsgType k_type = MsgType::WorkerGone;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&WorkerGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

} // namespace gsscoop::core
