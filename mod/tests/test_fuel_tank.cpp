#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/FuelTankSync.h"

#include <limits>
#include <variant>

using namespace gsscoop::core;

TEST(fuel_tank_first_reading_is_the_baseline)
{
    FuelTankSync s;
    CHECK(!s.observe(60.25f).has_value());
    CHECK(!s.observe(60.255f).has_value()); // float noise
    const auto d = s.observe(55.f);
    CHECK(d.has_value());
    CHECK_NEAR(*d, -5.25f, 0.001);
    CHECK(!s.observe(55.f).has_value());
}

TEST(fuel_tank_mod_changes_are_not_reported)
{
    FuelTankSync s;
    s.observe(100.f);
    s.set_known(160.f); // the host's level was applied
    CHECK(!s.observe(160.f).has_value());
    const auto d = s.observe(150.f);
    CHECK(d.has_value());
    CHECK_NEAR(*d, -10.f, 0.001);
}

TEST(fuel_tank_rebase_drops_the_old_baseline)
{
    FuelTankSync s;
    s.observe(100.f);
    s.rebase();
    CHECK(!s.observe(20.f).has_value());
    CHECK(s.known().has_value() && *s.known() == 20.f);
}

TEST(fuel_tank_keeps_only_the_latest_held_level)
{
    FuelTankSync s;
    CHECK(!s.take_held().has_value());
    s.hold(TankLevelMsg{0, 10.f, 200.f});
    s.hold(TankLevelMsg{0, 12.f, 200.f});
    const auto held = s.take_held();
    CHECK(held.has_value() && held->level == 12.f);
    CHECK(!s.take_held().has_value());
    s.hold(TankLevelMsg{0, 1.f, 200.f});
    s.reset();
    CHECK(!s.take_held().has_value());
}

TEST(fuel_tank_target_stays_within_the_tank)
{
    CHECK_NEAR(tank_target(60.f, 100.f, 200.f), 160.f, 0.001);
    CHECK_NEAR(tank_target(150.f, 100.f, 200.f), 200.f, 0.001);
    CHECK_NEAR(tank_target(5.f, -20.f, 200.f), 0.f, 0.001);
    CHECK_NEAR(tank_target(150.f, 100.f, 0.f), 250.f, 0.001); // capacity unknown
}

TEST(fuel_tank_pay_limit_follows_the_price)
{
    CHECK_NEAR(fuel_pay_limit(22.f, 2.99f), 22.f * 2.99f * 2.f + 25.f, 0.01);
    CHECK(fuel_pay_limit(22.f, 2.99f) > 65.68f); // a traced fill
    CHECK_NEAR(fuel_pay_limit(0.f, 2.99f), 25.f, 0.001);
    CHECK_NEAR(fuel_pay_limit(-5.f, 2.99f), 25.f, 0.001);
    CHECK_NEAR(fuel_pay_limit(10.f, std::numeric_limits<float>::quiet_NaN()), 25.f, 0.001);
}

TEST(fuel_tank_messages_reject_bad_values)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    auto rejected = [](const Message& m) { return !decode(encode(m)).has_value(); };
    CHECK(!rejected(TankLevelMsg{0, 0.f, 200.f}));
    CHECK(rejected(TankLevelMsg{2, 10.f, 200.f}));
    CHECK(rejected(TankLevelMsg{0, -1.f, 200.f}));
    CHECK(rejected(TankLevelMsg{0, nan, 200.f}));
    CHECK(rejected(TankLevelMsg{0, 10.f, k_max_litres * 2}));
    CHECK(!rejected(TankDeltaMsg{0, -0.5f}));
    CHECK(rejected(TankDeltaMsg{0, 0.f}));
    CHECK(rejected(TankDeltaMsg{0, 0.001f}));
    CHECK(rejected(TankDeltaMsg{0, nan}));
    CHECK(rejected(TankDeltaMsg{0, -k_max_litres * 2}));
    CHECK(rejected(TankDeltaMsg{5, 1.f}));
    CHECK(rejected(CheckoutResultMsg{7, 51, 0, 1.f, -1.f}));
    CHECK(rejected(CheckoutResultMsg{7, 51, 0, 1.f, nan}));
    const auto r = decode(encode(CheckoutResultMsg{7, 51, 0, 65.68f, 21.97f}));
    const auto* rm = r ? std::get_if<CheckoutResultMsg>(&*r) : nullptr;
    CHECK(rm != nullptr && rm->spent_fuel == 21.97f);
}

TEST(fuel_tank_messages_go_the_right_way)
{
    CHECK(direction_of<TankDeltaMsg>() == Direction::ToHost);
    CHECK(direction_of<TankLevelMsg>() == Direction::ToClient);
}

TEST(fuel_valve_args_round_trip_and_reject_bad_input)
{
    const auto args = decode_fuel_valve(encode_fuel_valve(FuelValveArgs{{-1500.5f, 20.25f, 98.f}}));
    CHECK(args.has_value() && args->pos.x == -1500.5f && args->pos.z == 98.f);
    CHECK(!decode_fuel_valve(encode_fuel_valve(FuelValveArgs{{0.f, std::numeric_limits<float>::infinity(), 0.f}}))
               .has_value());
    CHECK(!decode_fuel_valve(encode_fuel_valve(FuelValveArgs{{3e6f, 0.f, 0.f}})).has_value());
    Bytes extra = encode_fuel_valve(FuelValveArgs{});
    extra.push_back(1);
    CHECK(!decode_fuel_valve(extra).has_value());
    Bytes short_args = encode_fuel_valve(FuelValveArgs{});
    short_args.pop_back();
    CHECK(!decode_fuel_valve(short_args).has_value());
}

TEST(fuel_tank_follow_keeps_an_unsent_change_for_the_next_report)
{
    FuelTankSync sync;
    sync.observe(100.f);
    // The pump took 3 L here since the last report; the host says 90.
    CHECK_EQ(sync.follow(90.f, 97.f), 87.f);
    const auto delta = sync.observe(87.f);
    CHECK(delta.has_value());
    CHECK_EQ(*delta, -3.f);
    CHECK(!sync.observe(87.f).has_value());
}

TEST(fuel_tank_follow_without_a_local_change_is_the_host_level)
{
    FuelTankSync sync;
    CHECK_EQ(sync.follow(50.f, 80.f), 50.f);
    CHECK(!sync.observe(50.f).has_value());
    CHECK_EQ(sync.follow(40.f, 50.f), 40.f);
    CHECK(!sync.observe(40.f).has_value());
}
