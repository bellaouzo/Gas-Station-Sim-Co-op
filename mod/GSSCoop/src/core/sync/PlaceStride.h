#pragma once
// How often a client moves a replica. Moving an actor is the costly part of showing the host's customers,
// and far from the local player a step of two or three frames can't be told from one.
#include "core/Types.h"

#include <cstdint>

namespace gsscoop::core
{

inline constexpr float k_place_near_cm = 5000.f; // every frame inside this
inline constexpr float k_place_far_cm = 10000.f;
// Past the near and far distances a replica is moved about this often, however fast the frames come.
inline constexpr double k_place_mid_interval = 1.0 / 30.0;
inline constexpr double k_place_far_interval = 1.0 / 20.0;
inline constexpr int k_place_max_stride = 4;

// On every how many frames a replica at pos is moved: 1 near the viewer or when frames are slow already.
int place_stride(const Vec3& viewer, const Vec3& pos, double frame_seconds);

// Counts frames for one replica.
class PlaceSkip
{
  public:
    // Replicas start on different frames, so a stride doesn't move them all in the same one.
    void stagger(NetId id) { m_waited = static_cast<std::uint8_t>(id % k_place_max_stride); }
    // Once a frame: true on the frames the replica is moved.
    bool due(int stride)
    {
        if (++m_waited < stride)
        {
            return false;
        }
        m_waited = 0;
        return true;
    }

  private:
    std::uint8_t m_waited{};
};

// Where the local player is, for place_stride. Without one every replica is moved every frame.
struct PlaceView
{
    Vec3 at;
    double frame_seconds{};
    bool known{};

    int stride(const Vec3& pos) const { return known ? place_stride(at, pos, frame_seconds) : 1; }
};

} // namespace gsscoop::core
