#pragma once
// One write and one read per message, after the type byte. read returns false for anything malformed.
// Messages with k_fields use the templates in Fields.h; the rest are written by hand below.
// Internal to core/protocol: encode() and decode() in Protocol.cpp are the public way in.
#include "Fields.h"
#include "Protocol.h"

#include <cmath>

namespace gsscoop::core
{

// A little under UE4's WORLD_MAX; anything farther is garbage, not a place in the world.
inline constexpr float k_max_coord = 2'000'000.f;

inline bool finite_vec(const Vec3& v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

inline bool plausible_pos(const Vec3& v)
{
    return finite_vec(v) && std::abs(v.x) <= k_max_coord && std::abs(v.y) <= k_max_coord &&
           std::abs(v.z) <= k_max_coord;
}

inline bool finite_rot(const Rot3& r)
{
    return std::isfinite(r.pitch) && std::isfinite(r.yaw) && std::isfinite(r.roll);
}

inline bool plausible_time(double t)
{
    return std::isfinite(t) && t >= 0.0;
}

// SessionCodec.cpp
void write(ByteWriter& w, const HelloMsg& m);
void write(ByteWriter& w, const WelcomeMsg& m);
void write(ByteWriter& w, const TransformMsg& m);
void write(ByteWriter& w, const WorldBeginMsg& m);
void write(ByteWriter& w, const WorldChunkMsg& m);
void write(ByteWriter& w, const WorldAckMsg& m);
bool read(ByteReader& r, HelloMsg& m);
bool read(ByteReader& r, WelcomeMsg& m);
bool read(ByteReader& r, TransformMsg& m);
bool read(ByteReader& r, WorldBeginMsg& m);
bool read(ByteReader& r, WorldChunkMsg& m);
bool read(ByteReader& r, WorldAckMsg& m);

// CustomerCodec.cpp
void write(ByteWriter& w, const CustomerSpawnMsg& m);
void write(ByteWriter& w, const CustomerGoneMsg& m);
void write(ByteWriter& w, const AiTransformsMsg& m);
void write(ByteWriter& w, const CustomerAnimMsg& m);
void write(ByteWriter& w, const CustomerMontageMsg& m);
void write(ByteWriter& w, const CustomerTaskMsg& m);
void write(ByteWriter& w, const CheckoutBasketMsg& m);
void write(ByteWriter& w, const CheckoutResultMsg& m);
bool read(ByteReader& r, CustomerSpawnMsg& m);
bool read(ByteReader& r, CustomerGoneMsg& m);
bool read(ByteReader& r, AiTransformsMsg& m);
bool read(ByteReader& r, CustomerAnimMsg& m);
bool read(ByteReader& r, CustomerMontageMsg& m);
bool read(ByteReader& r, CustomerTaskMsg& m);
bool read(ByteReader& r, CheckoutBasketMsg& m);
bool read(ByteReader& r, CheckoutResultMsg& m);

} // namespace gsscoop::core
