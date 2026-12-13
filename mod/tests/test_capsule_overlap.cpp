#include "Check.h"
#include "core/sync/CapsuleOverlap.h"

#include <cmath>

using namespace gsscoop::core;

namespace
{

bool near(float a, float b)
{
    return std::abs(a - b) < 0.01f;
}

Capsule at(float x, float y, float z, float radius = 35.f, float half = 90.f)
{
    return {{x, y, z}, radius, half};
}

} // namespace

TEST(capsule_overlap_side_by_side)
{
    CHECK(near(capsule_overlap(at(0, 0, 0), at(60, 0, 0)), 10.f));
    CHECK(near(capsule_overlap(at(0, 0, 0), at(0, 70, 0)), 0.f));
    CHECK(near(capsule_overlap(at(0, 0, 0), at(30, 40, 0)), 20.f));
    CHECK(near(capsule_overlap(at(0, 0, 0), at(100, 0, 0)), -30.f));
}

TEST(capsule_overlap_counts_height)
{
    // Cores reach 55 cm up and down, so up to 110 cm apart in height they are just side by side.
    CHECK(near(capsule_overlap(at(0, 0, 0), at(60, 0, 100)), 10.f));
    CHECK(near(capsule_overlap(at(0, 0, 0), at(0, 0, 150)), 30.f));
    CHECK(near(capsule_overlap(at(0, 0, 0), at(0, 0, 200)), -20.f));
    CHECK(near(capsule_overlap(at(0, 0, 0), at(0, 0, -200)), -20.f));
}

TEST(capsule_overlap_of_different_sizes)
{
    CHECK(near(capsule_overlap(at(0, 0, 0, 40.f, 80.f), at(65, 0, 0, 30.f, 100.f)), 5.f));
    // A capsule shorter than its diameter is a sphere.
    CHECK(near(capsule_overlap(at(0, 0, 0, 30.f, 10.f), at(0, 0, 50, 30.f, 10.f)), 10.f));
}

TEST(puppet_blocks_until_lag_pushes_it_in_and_again_once_apart)
{
    CHECK(puppet_blocks(true, -50.f));
    CHECK(puppet_blocks(true, 0.f));
    CHECK(puppet_blocks(true, k_puppet_let_through));
    CHECK(!puppet_blocks(true, k_puppet_let_through + 0.1f));
    CHECK(!puppet_blocks(false, 3.f));
    CHECK(puppet_blocks(false, k_puppet_block_again));
    CHECK(puppet_blocks(false, -10.f));
}
