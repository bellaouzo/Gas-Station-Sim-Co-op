#include "Check.h"
#include "core/protocol/VehicleMessages.h"
#include "core/sync/VehicleFuelSync.h"

#include <limits>

using namespace gsscoop::core;

TEST(vehicle_fuel_first_reading_per_vehicle_is_the_baseline)
{
    VehicleFuelSync s;
    CHECK(!s.observe(12, 40.f).has_value());
    CHECK(!s.observe(13, 10.f).has_value());
    const auto d = s.observe(12, 39.5f);
    CHECK(d.has_value());
    CHECK_NEAR(*d, -0.5f, 0.001);
    CHECK(!s.observe(13, 10.f).has_value());
}

TEST(vehicle_fuel_client_keeps_its_unsent_drive)
{
    VehicleFuelSync s;
    s.observe(12, 40.f);
    // the client drove 1.5 L since its last report, then the host's level arrives
    const float target = s.follow(12, 45.f, 38.5f);
    CHECK_NEAR(target, 43.5f, 0.001);
    // once the tank holds the target, the drive is still reported
    const auto d = s.observe(12, 43.5f);
    CHECK(d.has_value());
    CHECK_NEAR(*d, -1.5f, 0.001);
}

TEST(vehicle_fuel_follow_without_local_change_is_the_host_level)
{
    VehicleFuelSync s;
    s.observe(12, 20.f);
    CHECK_NEAR(s.follow(12, 30.f, 20.f), 30.f, 0.001);
    CHECK(!s.observe(12, 30.f).has_value());
}

TEST(vehicle_fuel_set_known_hides_the_mods_own_change)
{
    VehicleFuelSync s;
    s.observe(12, 0.f);
    s.set_known(12, 20.f); // the host's level was applied
    CHECK(!s.observe(12, 20.f).has_value());
    CHECK(s.known(12).has_value() && *s.known(12) == 20.f);
    CHECK(!s.known(99).has_value());
}

TEST(vehicle_fuel_rebase_starts_a_new_baseline)
{
    VehicleFuelSync s;
    s.observe(12, 40.f);
    s.rebase(12);
    CHECK(!s.observe(12, 5.f).has_value());
}

TEST(vehicle_fuel_host_sends_only_changes)
{
    VehicleFuelSync s;
    CHECK(s.to_send(12, 40.f, 100.f).has_value());
    CHECK(!s.to_send(12, 40.005f, 100.f).has_value());
    const auto moved = s.to_send(12, 39.f, 100.f);
    CHECK(moved.has_value() && moved->vehicle == 12 && moved->level == 39.f && moved->capacity == 100.f);
    CHECK(s.to_send(12, 39.f, 120.f).has_value());
    s.resend(12);
    CHECK(s.to_send(12, 39.f, 120.f).has_value());
    const auto empty = s.to_send(13, -0.5f, 100.f);
    CHECK(empty.has_value() && empty->level == 0.f);
}

TEST(vehicle_fuel_held_levels_wait_for_the_vehicle)
{
    VehicleFuelSync s;
    s.hold(VehicleFuelMsg{12, 10.f, 100.f});
    s.hold(VehicleFuelMsg{12, 8.f, 100.f});
    CHECK(s.held().size() == 1);
    const auto held = s.take_held(12);
    CHECK(held.has_value() && held->level == 8.f);
    CHECK(!s.take_held(12).has_value());
    CHECK(s.held().empty());
    s.remember(VehicleFuelMsg{12, 8.f, 100.f});
    CHECK(s.last_host(12).has_value() && s.last_host(12)->level == 8.f);
    s.reset();
    CHECK(!s.last_host(12).has_value());
}

TEST(vehicle_fuel_adjust_stays_in_the_tank)
{
    CHECK_NEAR(vehicle_fuel_adjust(10.f, -4.f, 100.f), -4.f, 0.001);
    CHECK_NEAR(vehicle_fuel_adjust(3.f, -4.f, 100.f), -3.f, 0.001);
    CHECK_NEAR(vehicle_fuel_adjust(90.f, 20.f, 100.f), 10.f, 0.001);
    CHECK_NEAR(vehicle_fuel_adjust(90.f, 20.f, 0.f), 20.f, 0.001);
}

TEST(vehicle_fuel_messages_reject_bad_values)
{
    CHECK((VehicleFuelMsg{12, 0.f, 100.f}.valid()));
    CHECK(!(VehicleFuelMsg{0, 1.f, 100.f}.valid()));
    CHECK(!(VehicleFuelMsg{12, -1.f, 100.f}.valid()));
    CHECK(!(VehicleFuelMsg{12, std::numeric_limits<float>::quiet_NaN(), 100.f}.valid()));
    CHECK((VehicleFuelDeltaMsg{12, -0.25f}.valid()));
    CHECK(!(VehicleFuelDeltaMsg{12, 0.f}.valid()));
    CHECK(!(VehicleFuelDeltaMsg{0, 1.f}.valid()));
    CHECK(!(VehicleFuelDeltaMsg{12, std::numeric_limits<float>::infinity()}.valid()));
}

TEST(vehicle_fuel_report_holds_a_slow_drain_back)
{
    VehicleFuelSync s;
    CHECK(!s.report(12, 40.f, 0.0).has_value()); // baseline
    CHECK(!s.report(12, 39.98f, 0.25).has_value());
    CHECK(!s.report(12, 39.96f, 0.50).has_value());
    CHECK(!s.report(12, 39.94f, 1.00).has_value());
    const auto d = s.report(12, 39.92f, 0.25 + VehicleFuelSync::k_report_every);
    CHECK(d.has_value());
    CHECK_NEAR(*d, -0.08f, 0.001);
    // the next drain starts its own wait
    CHECK(!s.report(12, 39.90f, 1.50).has_value());
    CHECK(s.report(12, 39.90f, 2.50).has_value());
    CHECK(!s.report(12, 39.90f, 9.00).has_value()); // nothing new to report
}

TEST(vehicle_fuel_report_sends_a_pour_a_big_drain_and_an_empty_tank_at_once)
{
    VehicleFuelSync s;
    s.report(12, 10.f, 0.0);
    const auto pour = s.report(12, 15.f, 0.25);
    CHECK(pour.has_value());
    CHECK_NEAR(*pour, 5.f, 0.001);
    const auto big = s.report(12, 15.f - VehicleFuelSync::k_report_now, 0.50);
    CHECK(big.has_value());
    s.report(13, 0.05f, 0.0);
    const auto empty = s.report(13, 0.f, 0.25);
    CHECK(empty.has_value());
    CHECK_NEAR(*empty, -0.05f, 0.001);
}

TEST(vehicle_fuel_report_keeps_the_drain_across_a_host_level)
{
    VehicleFuelSync s;
    s.report(12, 40.f, 0.0);
    CHECK(!s.report(12, 39.95f, 0.25).has_value());
    // the host's level arrives; the tank is set to it plus the drain not reported yet
    const float target = s.follow(12, 50.f, 39.95f);
    CHECK_NEAR(target, 49.95f, 0.001);
    const auto d = s.report(12, 49.93f, 0.25 + VehicleFuelSync::k_report_every);
    CHECK(d.has_value());
    CHECK_NEAR(*d, -0.07f, 0.001);
}
