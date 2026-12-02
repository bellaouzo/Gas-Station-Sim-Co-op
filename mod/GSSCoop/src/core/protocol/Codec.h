#pragma once
// One write and one read per message, after the type byte. read returns false for anything malformed.
// Internal to core/protocol: encode() and decode() in Protocol.cpp are the public way in.
#include "Protocol.h"

#include <cmath>

namespace gsscoop::core
{

class ByteReader;
class ByteWriter;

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
void write(ByteWriter& w, const RejectMsg& m);
void write(ByteWriter& w, const PlayerJoinedMsg& m);
void write(ByteWriter& w, const PlayerLeftMsg& m);
void write(ByteWriter& w, const TransformMsg& m);
void write(ByteWriter& w, const EntityBindMsg& m);
void write(ByteWriter& w, const EntityGoneMsg& m);
void write(ByteWriter& w, const ActionRequestMsg& m);
void write(ByteWriter& w, const ActionResultMsg& m);
void write(ByteWriter& w, const ActionAppliedMsg& m);
void write(ByteWriter& w, const WorldBeginMsg& m);
void write(ByteWriter& w, const WorldChunkMsg& m);
void write(ByteWriter& w, const WorldAckMsg& m);
bool read(ByteReader& r, HelloMsg& m);
bool read(ByteReader& r, WelcomeMsg& m);
bool read(ByteReader& r, RejectMsg& m);
bool read(ByteReader& r, PlayerJoinedMsg& m);
bool read(ByteReader& r, PlayerLeftMsg& m);
bool read(ByteReader& r, TransformMsg& m);
bool read(ByteReader& r, EntityBindMsg& m);
bool read(ByteReader& r, EntityGoneMsg& m);
bool read(ByteReader& r, ActionRequestMsg& m);
bool read(ByteReader& r, ActionResultMsg& m);
bool read(ByteReader& r, ActionAppliedMsg& m);
bool read(ByteReader& r, WorldBeginMsg& m);
bool read(ByteReader& r, WorldChunkMsg& m);
bool read(ByteReader& r, WorldAckMsg& m);

// StateCodec.cpp
void write(ByteWriter& w, const MoneyStateMsg& m);
void write(ByteWriter& w, const MoneyDeltaMsg& m);
void write(ByteWriter& w, const TimeSyncMsg& m);
void write(ByteWriter& w, const ShelfContentsMsg& m);
void write(ByteWriter& w, const ShelfStockMsg& m);
void write(ByteWriter& w, const ShelfDeltaMsg& m);
void write(ByteWriter& w, const WarehouseContentsMsg& m);
void write(ByteWriter& w, const WarehouseStockMsg& m);
void write(ByteWriter& w, const WarehouseDeltaMsg& m);
void write(ByteWriter& w, const LockClaimMsg& m);
void write(ByteWriter& w, const LockReleaseMsg& m);
void write(ByteWriter& w, const LockStateMsg& m);
bool read(ByteReader& r, MoneyStateMsg& m);
bool read(ByteReader& r, MoneyDeltaMsg& m);
bool read(ByteReader& r, TimeSyncMsg& m);
bool read(ByteReader& r, ShelfContentsMsg& m);
bool read(ByteReader& r, ShelfStockMsg& m);
bool read(ByteReader& r, ShelfDeltaMsg& m);
bool read(ByteReader& r, WarehouseContentsMsg& m);
bool read(ByteReader& r, WarehouseStockMsg& m);
bool read(ByteReader& r, WarehouseDeltaMsg& m);
bool read(ByteReader& r, LockClaimMsg& m);
bool read(ByteReader& r, LockReleaseMsg& m);
bool read(ByteReader& r, LockStateMsg& m);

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
