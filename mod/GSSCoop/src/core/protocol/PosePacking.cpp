#include "PosePacking.h"

#include "Checks.h"
#include "CustomerMessages.h"
#include "ItemMessages.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

// The wire's bit 7 of an AiPose's flags: pitch and roll follow the yaw. Never set in AiPose::flags.
constexpr std::uint8_t k_wire_tilted = 0x80;

void write_i24(ByteWriter& w, std::int32_t v)
{
    const auto u = static_cast<std::uint32_t>(v);
    w.u8(static_cast<std::uint8_t>(u));
    w.u8(static_cast<std::uint8_t>(u >> 8));
    w.u8(static_cast<std::uint8_t>(u >> 16));
}

std::int32_t read_i24(ByteReader& r)
{
    std::uint32_t u = r.u8();
    u |= static_cast<std::uint32_t>(r.u8()) << 8;
    u |= static_cast<std::uint32_t>(r.u8()) << 16;
    if (u & 0x800000u)
    {
        u |= 0xFF000000u;
    }
    return static_cast<std::int32_t>(u);
}

} // namespace

std::int32_t pack_coord(float cm)
{
    if (std::isnan(cm))
    {
        return 0;
    }
    return static_cast<std::int32_t>(std::lround(std::clamp(cm, -k_max_coord, k_max_coord) / k_packed_pos_step));
}

float unpack_coord(std::int32_t units)
{
    return static_cast<float>(units) * k_packed_pos_step;
}

std::uint16_t pack_angle(float deg)
{
    if (!std::isfinite(deg))
    {
        return 0;
    }
    const double turns = static_cast<double>(deg) / 360.0;
    const auto units = std::llround((turns - std::floor(turns)) * 65536.0);
    return static_cast<std::uint16_t>(units & 0xFFFF);
}

float unpack_angle(std::uint16_t units)
{
    const float deg = static_cast<float>(units) * k_packed_angle_step;
    return deg > 180.f ? deg - 360.f : deg;
}

void write_packed_pos(ByteWriter& w, const Vec3& pos)
{
    write_i24(w, pack_coord(pos.x));
    write_i24(w, pack_coord(pos.y));
    write_i24(w, pack_coord(pos.z));
}

Vec3 read_packed_pos(ByteReader& r)
{
    Vec3 pos;
    pos.x = unpack_coord(read_i24(r));
    pos.y = unpack_coord(read_i24(r));
    pos.z = unpack_coord(read_i24(r));
    return pos;
}

void write_varint(ByteWriter& w, std::uint32_t v)
{
    while (v >= 0x80)
    {
        w.u8(static_cast<std::uint8_t>(v | 0x80));
        v >>= 7;
    }
    w.u8(static_cast<std::uint8_t>(v));
}

bool read_varint(ByteReader& r, std::uint32_t& v)
{
    v = 0;
    for (int shift = 0; shift <= 28; shift += 7)
    {
        const std::uint8_t byte = r.u8();
        if (shift == 28 && byte > 0x0F)
        {
            return false;
        }
        v |= static_cast<std::uint32_t>(byte & 0x7F) << shift;
        if (!(byte & 0x80))
        {
            return byte != 0 || shift == 0;
        }
    }
    return false;
}

void AiPose::pack(ByteWriter& w) const
{
    const std::uint16_t pitch = pack_angle(rot.pitch);
    const std::uint16_t roll = pack_angle(rot.roll);
    const bool tilted = pitch != 0 || roll != 0;
    w.u8(static_cast<std::uint8_t>((flags & k_pose_flags) | (tilted ? k_wire_tilted : 0)));
    write_varint(w, id);
    write_packed_pos(w, pos);
    w.u16(pack_angle(rot.yaw));
    if (tilted)
    {
        w.u16(pitch);
        w.u16(roll);
    }
}

bool AiPose::unpack(ByteReader& r)
{
    const std::uint8_t wire = r.u8();
    flags = wire & k_pose_flags;
    if (!read_varint(r, id))
    {
        return false;
    }
    pos = read_packed_pos(r);
    rot = {0.f, unpack_angle(r.u16()), 0.f};
    if (!(wire & k_wire_tilted))
    {
        return true;
    }
    const std::uint16_t pitch = r.u16();
    const std::uint16_t roll = r.u16();
    rot.pitch = unpack_angle(pitch);
    rot.roll = unpack_angle(roll);
    return pitch != 0 || roll != 0;
}

void ToolPartPose::pack(ByteWriter& w) const
{
    write_packed_pos(w, offset);
    w.u16(pack_angle(rot.pitch));
    w.u16(pack_angle(rot.yaw));
    w.u16(pack_angle(rot.roll));
}

bool ToolPartPose::unpack(ByteReader& r)
{
    offset = read_packed_pos(r);
    rot.pitch = unpack_angle(r.u16());
    rot.yaw = unpack_angle(r.u16());
    rot.roll = unpack_angle(r.u16());
    return true;
}

void ItemPose::pack(ByteWriter& w) const
{
    write_varint(w, id);
    write_packed_pos(w, pos);
    w.u16(pack_angle(rot.pitch));
    w.u16(pack_angle(rot.yaw));
    w.u16(pack_angle(rot.roll));
}

bool ItemPose::unpack(ByteReader& r)
{
    if (!read_varint(r, id))
    {
        return false;
    }
    pos = read_packed_pos(r);
    rot.pitch = unpack_angle(r.u16());
    rot.yaw = unpack_angle(r.u16());
    rot.roll = unpack_angle(r.u16());
    return true;
}

} // namespace gsscoop::core
