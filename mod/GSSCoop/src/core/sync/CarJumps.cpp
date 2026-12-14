#include "CarJumps.h"

#include <cmath>

namespace gsscoop::core
{

void CarJumps::mark(NetId id)
{
    m_cars[id].marked = true;
}

bool CarJumps::observe(NetId id, const Vec3& pos, double now)
{
    Car& car = m_cars[id];
    const float dx = pos.x - car.pos.x;
    const float dy = pos.y - car.pos.y;
    const float dz = pos.z - car.pos.z;
    car.step = car.seen ? std::sqrt(dx * dx + dy * dy + dz * dz) : 0.f;
    const double span = now - car.time;
    // A long gap between reads (a hitch) lets a car drive far, so the distance alone says nothing.
    const bool jumped = car.seen && car.step > k_min_jump_cm && (span <= 0.0 || car.step / span > k_max_speed);
    const bool snap = jumped || car.marked;
    car.pos = pos;
    car.time = now;
    car.seen = true;
    car.marked = false;
    return snap;
}

float CarJumps::last_step(NetId id) const
{
    const auto it = m_cars.find(id);
    return it != m_cars.end() ? it->second.step : 0.f;
}

} // namespace gsscoop::core
