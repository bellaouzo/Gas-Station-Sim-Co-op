#pragma once
// Host: which cars the game moved further at once than they could drive, so clients place them there
// instead of interpolating across the gap. Fed the pose read for each car at every send.
#include "core/Types.h"

#include <map>

namespace gsscoop::core
{

class CarJumps
{
  public:
    // Shorter jumps from a standstill are eased in on the client (SettleBlend), as a car put on a lift is.
    static constexpr float k_min_jump_cm = 400.f;
    static constexpr double k_max_speed = 6000.0; // cm/s

    // The game teleported the car: its next read counts as a jump, however short.
    void mark(NetId id);
    // True when the car jumped since its last read.
    bool observe(NetId id, const Vec3& pos, double now);
    // How far the car moved between its last two reads, in cm.
    float last_step(NetId id) const;
    void forget(NetId id) { m_cars.erase(id); }
    void clear() { m_cars.clear(); }

  private:
    struct Car
    {
        Vec3 pos;
        double time{};
        float step{};
        bool seen{};
        bool marked{};
    };

    std::map<NetId, Car> m_cars;
};

} // namespace gsscoop::core
