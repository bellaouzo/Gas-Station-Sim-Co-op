#pragma once
// Shelves and decorations placed, moved and removed in construction mode (docs/systems/building.md,
// "Implemented: placing"); part of the Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cstdint>
#include <string>
#include <tuple>

namespace gsscoop::core
{

// Host: a piece everyone should have, where it stands now. token answers a client's PlacePiece action,
// else 0. from_level: the host's actor came with a level, so a client only pairs it with its own and
// never spawns one.
struct PieceSpawnMsg
{
    static constexpr MsgType k_type = MsgType::PieceSpawn;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::string piece_class;
    Vec3 pos;
    Rot3 rot;
    std::uint32_t token{};
    bool from_level{};

    static constexpr auto k_fields =
        std::tuple{&PieceSpawnMsg::id,  &PieceSpawnMsg::piece_class, &PieceSpawnMsg::pos,
                   &PieceSpawnMsg::rot, &PieceSpawnMsg::token,       &PieceSpawnMsg::from_level};
    bool valid() const { return id != k_no_entity && !piece_class.empty() && plausible_pos(pos) && finite_rot(rot); }
};

// Host: a piece was put down somewhere else.
struct PieceMoveMsg
{
    static constexpr MsgType k_type = MsgType::PieceMove;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields = std::tuple{&PieceMoveMsg::id, &PieceMoveMsg::pos, &PieceMoveMsg::rot};
    bool valid() const { return id != k_no_entity && plausible_pos(pos) && finite_rot(rot); }
};

// Host: a piece was stored or removed.
struct PieceGoneMsg
{
    static constexpr MsgType k_type = MsgType::PieceGone;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&PieceGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

// Host, to a joining player after its PieceSpawn list.
struct PiecesSyncedMsg
{
    static constexpr MsgType k_type = MsgType::PiecesSynced;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint32_t count{};

    static constexpr auto k_fields = std::tuple{&PiecesSyncedMsg::count};
};

} // namespace gsscoop::core
