#include "Check.h"
#include "core/tools/ToolPresets.h"

#include <cmath>
#include <string>

using namespace gsscoop::core;

TEST(tool_register_dirt_levels)
{
    const auto clean = register_dirt(RegisterDirt::Clean, 1000.f, 200.f);
    CHECK_NEAR(clean.current, 1000.f, 0.01);
    CHECK_NEAR(clean.max, 1000.f, 0.01);
    CHECK(!clean.critical);

    const auto half = register_dirt(RegisterDirt::Half, 1000.f, 200.f);
    CHECK_NEAR(half.current, 500.f, 0.01);
    CHECK(!half.critical);

    const auto almost = register_dirt(RegisterDirt::AlmostBlocked, 1000.f, 200.f);
    CHECK_NEAR(almost.current, 250.f, 0.01);
    CHECK(!almost.critical);

    const auto blocked = register_dirt(RegisterDirt::Blocked, 1000.f, 200.f);
    CHECK_NEAR(blocked.current, 100.f, 0.01);
    CHECK(blocked.critical);
}

TEST(tool_register_dirt_without_known_values)
{
    const auto blocked = register_dirt(RegisterDirt::Blocked, 0.f, 0.f);
    CHECK_NEAR(blocked.max, 1000.f, 0.01);
    CHECK_NEAR(blocked.current, 50.f, 0.01);
    CHECK(blocked.critical);
    // a block level at or past the maximum is ignored
    const auto almost = register_dirt(RegisterDirt::AlmostBlocked, 500.f, 800.f);
    CHECK_NEAR(almost.current, 75.f, 0.01);
    CHECK(!almost.critical);
    CHECK_EQ(std::string(register_dirt_text(RegisterDirt::AlmostBlocked)), std::string("almost blocked"));
}

TEST(tool_spawn_count_is_capped)
{
    CHECK_EQ(spawn_count(GiveAmount::One, 10), 1);
    CHECK_EQ(spawn_count(GiveAmount::Ten, 10), 10);
    CHECK_EQ(spawn_count(GiveAmount::Hundred, 10), 10);
    CHECK_EQ(spawn_count(GiveAmount::Max, 25), 25);
    CHECK_EQ(spawn_count(GiveAmount::Ten, 0), 1);
}

TEST(tool_scatter_stays_in_the_ring)
{
    const Vec3 center{100.f, -50.f, 30.f};
    const auto points = scatter_around(center, 12, 150.f, 400.f, 7);
    CHECK_EQ(points.size(), std::size_t{12});
    for (const auto& p : points)
    {
        const float d = std::hypot(p.x - center.x, p.y - center.y);
        CHECK(d >= 149.9f && d <= 400.1f);
        CHECK_NEAR(p.z, 30.f, 0.001);
    }
    const auto again = scatter_around(center, 12, 150.f, 400.f, 7);
    CHECK_NEAR(again[5].x, points[5].x, 0.001);
    CHECK(scatter_around(center, 0, 1.f, 2.f, 1).empty());
}

TEST(tool_tank_change_to_a_fraction)
{
    CHECK_NEAR(tank_change(1000.f, 10000.f, 0.5f), 4000.f, 0.01);
    CHECK_NEAR(tank_change(9000.f, 10000.f, 0.1f), -8000.f, 0.01);
    CHECK_NEAR(tank_change(0.f, 10000.f, 2.f), 10000.f, 0.01);
}

TEST(tool_pump_pressure_levels)
{
    CHECK_NEAR(pump_pressure(PumpLevel::Full, 80.f), 80.f, 0.01);
    CHECK_NEAR(pump_pressure(PumpLevel::Half, 80.f), 40.f, 0.01);
    CHECK_NEAR(pump_pressure(PumpLevel::Low, 80.f), 8.f, 0.01);
    CHECK_NEAR(pump_pressure(PumpLevel::Empty, 80.f), 0.f, 0.01);
    CHECK_NEAR(pump_pressure(PumpLevel::Full, -5.f), 0.f, 0.01);
    CHECK(std::string(pump_level_text(PumpLevel::Low)) == "low");
}

TEST(tool_vehicle_limit_steps)
{
    CHECK(vehicle_limit(10, GiveAmount::One, true) == 11);
    CHECK(vehicle_limit(10, GiveAmount::Ten, true) == 20);
    CHECK(vehicle_limit(10, GiveAmount::Max, true) == 60);
    CHECK(vehicle_limit(10, GiveAmount::Ten, false) == 1);
    CHECK(vehicle_limit(150, GiveAmount::Hundred, true) == k_most_vehicles);
    CHECK(vehicle_limit(0, GiveAmount::One, false) == 1);
}
