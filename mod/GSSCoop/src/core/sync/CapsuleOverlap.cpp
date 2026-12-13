#include "CapsuleOverlap.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{

float capsule_overlap(const Capsule& a, const Capsule& b)
{
    // The distance between the two core segments, less both radii.
    const float dx = a.centre.x - b.centre.x;
    const float dy = a.centre.y - b.centre.y;
    const float a_core = std::max(0.f, a.half_height - a.radius);
    const float b_core = std::max(0.f, b.half_height - b.radius);
    const float dz = std::max(0.f, std::abs(a.centre.z - b.centre.z) - a_core - b_core);
    return a.radius + b.radius - std::sqrt(dx * dx + dy * dy + dz * dz);
}

bool puppet_blocks(bool blocking, float overlap)
{
    return blocking ? overlap <= k_puppet_let_through : overlap <= k_puppet_block_again;
}

} // namespace gsscoop::core
