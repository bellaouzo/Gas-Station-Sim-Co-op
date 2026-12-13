#pragma once
// Whether a remote player's puppet should block the local player.
#include "core/Types.h"

namespace gsscoop::core
{

// An upright capsule: centre, radius and half height (hemispheres included), in cm.
struct Capsule
{
    Vec3 centre;
    float radius{};
    float half_height{};
};

// How deep two upright capsules overlap, in cm; negative is the gap between them.
float capsule_overlap(const Capsule& a, const Capsule& b);

// A puppet moved into the player by lag would make the player's movement push them out in one jump, so the
// puppet stops blocking once it is that deep in and starts again once they are apart.
bool puppet_blocks(bool blocking, float overlap);

constexpr float k_puppet_let_through = 5.f; // cm deep
constexpr float k_puppet_block_again = 1.f; // cm deep, or less

} // namespace gsscoop::core
