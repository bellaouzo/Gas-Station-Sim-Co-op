#pragma once
// Range checks for the valid() of messages and the hand-written codecs.
#include "core/Types.h"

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

// Litres of fuel: a station tank holds a few hundred, so anything past this is garbage.
inline constexpr float k_max_litres = 1'000'000.f;

inline bool plausible_litres(float litres)
{
    return std::isfinite(litres) && litres >= 0.f && litres <= k_max_litres;
}

} // namespace gsscoop::core
