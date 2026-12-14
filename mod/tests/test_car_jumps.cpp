#include "Check.h"
#include "core/sync/CarJumps.h"

using namespace gsscoop::core;

namespace
{

constexpr double k_send = 0.05;

Vec3 at(float x)
{
    return {x, 0.f, 0.f};
}

} // namespace

TEST(car_jumps_driving_is_not_a_jump)
{
    CarJumps jumps;
    // 30 m/s
    for (int i = 0; i < 100; ++i)
    {
        CHECK(!jumps.observe(5, at(static_cast<float>(i) * 150.f), i * k_send));
    }
}

TEST(car_jumps_a_far_jump_between_two_reads)
{
    CarJumps jumps;
    CHECK(!jumps.observe(5, at(0.f), 0.0));
    CHECK(!jumps.observe(5, at(0.f), k_send));
    CHECK(jumps.observe(5, at(2500.f), 2 * k_send));
    CHECK_NEAR(jumps.last_step(5), 2500.f, 1e-3);
    CHECK(!jumps.observe(5, at(2500.f), 3 * k_send));
}

TEST(car_jumps_a_short_hop_is_left_to_the_client)
{
    // the game's own unstuck moves a car 100 cm; a lift snaps a parked car up to a few metres
    CarJumps jumps;
    CHECK(!jumps.observe(5, at(0.f), 0.0));
    CHECK(!jumps.observe(5, at(100.f), k_send));
    CHECK(!jumps.observe(5, at(450.f), 2 * k_send));
}

TEST(car_jumps_a_hitch_is_not_a_jump)
{
    CarJumps jumps;
    CHECK(!jumps.observe(5, at(0.f), 0.0));
    CHECK(!jumps.observe(5, at(2000.f), 1.0)); // 20 m/s over a one second frame
}

TEST(car_jumps_the_first_read_is_not_a_jump)
{
    CarJumps jumps;
    CHECK(!jumps.observe(5, at(90000.f), 0.0));
    jumps.observe(6, at(0.f), 0.0);
    CHECK(!jumps.observe(7, at(5000.f), k_send));
}

TEST(car_jumps_a_marked_car_snaps_once_however_short)
{
    CarJumps jumps;
    jumps.observe(5, at(0.f), 0.0);
    jumps.mark(5);
    CHECK(jumps.observe(5, at(30.f), k_send));
    CHECK(!jumps.observe(5, at(60.f), 2 * k_send));
    jumps.mark(9); // marked before its first read
    CHECK(jumps.observe(9, at(10.f), 2 * k_send));
}

TEST(car_jumps_forget_and_clear)
{
    CarJumps jumps;
    jumps.observe(5, at(0.f), 0.0);
    jumps.forget(5);
    CHECK(!jumps.observe(5, at(5000.f), k_send)); // a new first read
    jumps.mark(5);
    jumps.clear();
    CHECK(!jumps.observe(5, at(0.f), 2 * k_send));
    CHECK_NEAR(jumps.last_step(42), 0.f, 1e-6);
}
