#include "Codec.h"

#include "core/Bytes.h"
#include "core/Version.h"

#include <algorithm>

namespace gsscoop::core
{
namespace
{

void write_player(ByteWriter& w, const PlayerInfo& p)
{
    w.u8(p.id);
    w.str(p.name);
}

PlayerInfo read_player(ByteReader& r)
{
    PlayerInfo p;
    p.id = r.u8();
    p.name = r.str();
    return p;
}

void write_identity(ByteWriter& w, const GameIdentity& id)
{
    w.str(id.mod_version);
    w.u32(id.game_build);
    const auto count = static_cast<std::uint8_t>(std::min(id.dlcs.size(), k_max_dlcs));
    w.u8(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        w.u32(id.dlcs[i]);
    }
}

bool read_identity(ByteReader& r, GameIdentity& id)
{
    id.mod_version = r.str();
    id.game_build = r.u32();
    const std::uint8_t count = r.u8();
    if (count > k_max_dlcs)
    {
        return false;
    }
    for (std::uint8_t i = 0; i < count && r.ok(); ++i)
    {
        const std::uint32_t dlc = r.u32();
        if (!id.dlcs.empty() && dlc <= id.dlcs.back())
        {
            return false;
        }
        id.dlcs.push_back(dlc);
    }
    return true;
}

} // namespace

void write(ByteWriter& w, const HelloMsg& m)
{
    w.u16(m.protocol_version);
    w.str(m.name);
    w.str(m.map);
    write_identity(w, m.identity);
    w.u8(static_cast<std::uint8_t>(m.purpose));
    w.str(m.room);
}

bool read(ByteReader& r, HelloMsg& m)
{
    m.protocol_version = r.u16();
    if (m.protocol_version != k_protocol_version)
    {
        r.skip_rest();  // the host only needs the version to reject it
        return true;
    }
    m.name = r.str();
    m.map = r.str();
    if (!read_identity(r, m.identity))
    {
        return false;
    }
    const std::uint8_t purpose = r.u8();
    m.purpose = static_cast<HelloPurpose>(purpose);
    m.room = r.str();
    return purpose <= static_cast<std::uint8_t>(HelloPurpose::World);
}

void write(ByteWriter& w, const WelcomeMsg& m)
{
    w.u8(m.your_id);
    const auto count = w.count8(m.players.size());
    for (std::size_t i = 0; i < count; ++i)
    {
        write_player(w, m.players[i]);
    }
    write_identity(w, m.host);
}

bool read(ByteReader& r, WelcomeMsg& m)
{
    m.your_id = r.u8();
    const std::uint8_t count = r.u8();
    for (std::uint8_t i = 0; i < count && r.ok(); ++i)
    {
        m.players.push_back(read_player(r));
    }
    return read_identity(r, m.host);
}

void write(ByteWriter& w, const RejectMsg& m)
{
    w.u8(static_cast<std::uint8_t>(m.reason));
    w.str(m.message);
}

bool read(ByteReader& r, RejectMsg& m)
{
    m.reason = static_cast<RejectReason>(r.u8());
    m.message = r.str();
    return true;
}

void write(ByteWriter& w, const PlayerJoinedMsg& m)
{
    write_player(w, m.player);
}

bool read(ByteReader& r, PlayerJoinedMsg& m)
{
    m.player = read_player(r);
    return true;
}

void write(ByteWriter& w, const PlayerLeftMsg& m)
{
    w.u8(m.id);
}

bool read(ByteReader& r, PlayerLeftMsg& m)
{
    m.id = r.u8();
    return true;
}

void write(ByteWriter& w, const TransformMsg& m)
{
    const auto& t = m.transform;
    w.u8(t.id);
    w.u32(t.seq);
    w.f64(t.time);
    w.vec3(t.pose.pos);
    w.rot3(t.pose.rot);
    w.vec3(t.pose.vel);
}

bool read(ByteReader& r, TransformMsg& m)
{
    auto& t = m.transform;
    t.id = r.u8();
    t.seq = r.u32();
    t.time = r.f64();
    t.pose.pos = r.vec3();
    t.pose.rot = r.rot3();
    t.pose.vel = r.vec3();
    return plausible_time(t.time) && plausible_pos(t.pose.pos) && finite_rot(t.pose.rot) &&
           plausible_pos(t.pose.vel);
}

void write(ByteWriter& w, const EntityBindMsg& m)
{
    w.u32(m.id);
    w.u8(static_cast<std::uint8_t>(m.kind));
    w.str(m.key);
    w.vec3(m.pos);
}

bool read(ByteReader& r, EntityBindMsg& m)
{
    m.id = r.u32();
    const std::uint8_t kind = r.u8();
    m.key = r.str();
    m.pos = r.vec3();
    m.kind = static_cast<EntityKind>(kind);
    return m.id != k_no_entity && (kind == 1 || kind == 2);
}

void write(ByteWriter& w, const EntityGoneMsg& m)
{
    w.u32(m.id);
}

bool read(ByteReader& r, EntityGoneMsg& m)
{
    m.id = r.u32();
    return m.id != k_no_entity;
}

void write(ByteWriter& w, const ActionRequestMsg& m)
{
    w.u32(m.request);
    w.u16(m.action);
    w.u32(m.entity);
    w.blob(m.args);
}

bool read(ByteReader& r, ActionRequestMsg& m)
{
    m.request = r.u32();
    m.action = r.u16();
    m.entity = r.u32();
    m.args = r.blob();
    return m.request != 0 && m.action != 0;
}

void write(ByteWriter& w, const ActionResultMsg& m)
{
    w.u32(m.request);
    w.u8(static_cast<std::uint8_t>(m.status));
    w.blob(m.data);
}

bool read(ByteReader& r, ActionResultMsg& m)
{
    m.request = r.u32();
    const std::uint8_t status = r.u8();
    m.data = r.blob();
    m.status = static_cast<ActionStatus>(status);
    return m.request != 0 && status <= static_cast<std::uint8_t>(ActionStatus::BadArgs);
}

void write(ByteWriter& w, const ActionAppliedMsg& m)
{
    w.u16(m.action);
    w.u32(m.entity);
    w.u8(m.by);
    w.blob(m.data);
}

bool read(ByteReader& r, ActionAppliedMsg& m)
{
    m.action = r.u16();
    m.entity = r.u32();
    m.by = r.u8();
    m.data = r.blob();
    return m.action != 0;
}

void write(ByteWriter& w, const WorldBeginMsg& m)
{
    w.u32(m.size);
    w.u32(m.crc);
    w.str(m.file);
    w.str(m.map);
}

bool read(ByteReader& r, WorldBeginMsg& m)
{
    m.size = r.u32();
    m.crc = r.u32();
    m.file = r.str();
    m.map = r.str();
    return m.size > 0 && m.size <= k_max_world_size && !m.file.empty();
}

void write(ByteWriter& w, const WorldChunkMsg& m)
{
    w.u32(m.offset);
    w.blob(m.data);
}

bool read(ByteReader& r, WorldChunkMsg& m)
{
    m.offset = r.u32();
    m.data = r.blob();
    return !m.data.empty() && m.offset <= k_max_world_size - m.data.size();
}

void write(ByteWriter& w, const WorldAckMsg& m)
{
    w.u32(m.received);
}

bool read(ByteReader& r, WorldAckMsg& m)
{
    m.received = r.u32();
    return m.received <= k_max_world_size;
}

} // namespace gsscoop::core
