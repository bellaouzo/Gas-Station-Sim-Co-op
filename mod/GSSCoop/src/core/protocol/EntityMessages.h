#pragma once
// Net ids for actors both sides already have; part of the Message variant.
#include "core/Types.h"
#include "MsgType.h"

#include <cstdint>
#include <string>
#include <tuple>

namespace gsscoop::core
{

enum class EntityKind : std::uint8_t
{
    Path = 1,   // level actor: key is its object path, identical on every machine
    Placed = 2, // spawned by the save on every machine: key is the class path, matched by position
};

struct EntityBindMsg
{
    static constexpr MsgType k_type = MsgType::EntityBind;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    EntityKind kind{EntityKind::Path};
    std::string key;
    Vec3 pos;

    static constexpr auto k_fields =
        std::tuple{&EntityBindMsg::id, &EntityBindMsg::kind, &EntityBindMsg::key, &EntityBindMsg::pos};
    bool valid() const { return id != k_no_entity && (kind == EntityKind::Path || kind == EntityKind::Placed); }
};

struct EntityGoneMsg
{
    static constexpr MsgType k_type = MsgType::EntityGone;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&EntityGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

// Host, after the EntityBind list of a resync: the last count binds were every entity it has.
struct EntitiesSyncedMsg
{
    static constexpr MsgType k_type = MsgType::EntitiesSynced;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint32_t count{};

    static constexpr auto k_fields = std::tuple{&EntitiesSyncedMsg::count};
};

} // namespace gsscoop::core
