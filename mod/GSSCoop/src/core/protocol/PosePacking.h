#pragma once
// Compact wire forms for the high-rate pose streams: fixed-point positions, 16-bit angles and ids as
// variable-length integers. Every decoded value encodes back to the same bytes.
#include "core/Bytes.h"
#include "core/Types.h"

#include <cstdint>

namespace gsscoop::core
{

// A quarter centimetre in 24 bits per axis reaches a little past k_max_coord.
inline constexpr float k_packed_pos_step = 0.25f;
inline constexpr float k_packed_angle_step = 360.f / 65536.f;

// Clamped to k_max_coord; not a number packs as 0.
std::int32_t pack_coord(float cm);
float unpack_coord(std::int32_t units);

// Any angle in degrees, wrapped. Unpacks into (-180, 180].
std::uint16_t pack_angle(float deg);
float unpack_angle(std::uint16_t units);

// 3 bytes per axis.
void write_packed_pos(ByteWriter& w, const Vec3& pos);
Vec3 read_packed_pos(ByteReader& r);

// 7 bits per byte, low bits first: 1 byte below 128, 2 below 16384. The read is false for a value
// written longer than it needs to be or past 32 bits.
void write_varint(ByteWriter& w, std::uint32_t v);
bool read_varint(ByteReader& r, std::uint32_t& v);

} // namespace gsscoop::core
