#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/DriveOwner.h"
#include "core/sync/EngineState.h"

#include <cmath>
#include <limits>

using namespace gsscoop::core;

namespace
{

constexpr double k_step = 0.05;

DriveSample at(float x, float hold = 0.f, std::uint8_t flags = 0, float target = 0.f)
{
    return DriveSample{Vec3{x, 0.f, 0.f}, Rot3{}, hold, target, flags};
}

VehiclePoseMsg pose()
{
    VehiclePoseMsg m;
    m.sender = 2;
    m.vehicle = 9;
    m.seq = 1;
    m.time = 3.0;
    m.flags = k_drive_moving | k_drive_full;
    m.pos = {100.f, 200.f, 50.f};
    m.fuel = 40.f;
    return m;
}

} // namespace

TEST(drive_streams_while_driving_then_sends_the_last_pose_at_rest)
{
    DriveOwner o;
    CHECK(o.sample(0.0, k_step, false, at(0)) == DriveSend::None); // nobody drove it
    CHECK(o.sample(0.1, k_step, true, at(0)) == DriveSend::Seat);
    CHECK(o.sample(0.12, k_step, true, at(50)) == DriveSend::None); // within the interval
    CHECK(o.sample(0.2, k_step, true, at(100)) == DriveSend::Stream);
    // Got out while still rolling: says so at once, then streams until it has stood still.
    CHECK(o.sample(0.21, k_step, false, at(150)) == DriveSend::Seat);
    CHECK(o.active());
    CHECK(o.sample(0.23, k_step, false, at(160)) == DriveSend::None);
    CHECK(o.sample(0.3, k_step, false, at(170)) == DriveSend::Stream);
    double t = 0.35;
    DriveSend last = DriveSend::None;
    for (; t < 2.0 && last != DriveSend::Last; t += k_step)
    {
        last = o.sample(t, k_step, false, at(170));
    }
    CHECK(last == DriveSend::Last);
    CHECK(t > 0.3 + RestDetector::k_still_for);
    CHECK(!o.active());
    CHECK(o.sample(t + 1.0, k_step, false, at(170)) == DriveSend::None);
}

TEST(drive_sends_arm_and_flag_changes_without_moving)
{
    DriveOwner o;
    CHECK(o.sample(0.0, k_step, true, at(0)) == DriveSend::Seat);
    CHECK(o.sample(0.1, k_step, true, at(0, 0.005f)) == DriveSend::None); // too small to show
    CHECK(o.sample(0.2, k_step, true, at(0, 0.05f)) == DriveSend::Stream);
    CHECK(o.sample(0.3, k_step, true, at(0, 0.05f, k_drive_full)) == DriveSend::Stream);
    CHECK(o.sample(0.4, k_step, true, at(0, 0.05f, k_drive_full)) == DriveSend::None);
    CHECK(o.sample(0.5, k_step, true, at(0, 0.05f, k_drive_full, 2.5f)) == DriveSend::Stream);
    CHECK(o.sample(1.6, k_step, true, at(0, 0.05f, k_drive_full, 2.5f)) == DriveSend::Stream); // keepalive
}

TEST(drive_streams_a_filling_bucket_at_the_send_rate)
{
    // Filling runs CurrentHoldDistance from 0 to 2.5 in a couple of seconds while the digger stands still.
    DriveOwner o;
    CHECK(o.sample(0.0, k_step, true, at(0, 0.f, 0, 2.5f)) == DriveSend::Seat);
    int sent = 0;
    for (int i = 1; i <= 40; ++i)
    {
        const double t = i * (k_step + 0.001);
        sent += o.sample(t, k_step, true, at(0, static_cast<float>(t) * 1.25f, 0, 2.5f)) == DriveSend::Stream;
    }
    CHECK(sent == 40);
}

TEST(driver_seats_follow_the_lock_and_the_drivers_poses)
{
    DriverSeats seats;
    constexpr NetId rudy = 7;
    CHECK(seats.driver(rudy, k_no_player) == k_no_player);
    CHECK(seats.driver(rudy, 2) == 2); // the lock alone, before any pose
    CHECK(seats.heard(rudy, 2, true));
    CHECK(!seats.heard(rudy, 2, true));
    CHECK(seats.driver(rudy, 2) == 2);
    CHECK(seats.driver(rudy, k_no_player) == 2); // without locks
    // Got out: the pose says so before the lock release arrives.
    CHECK(seats.heard(rudy, 2, false));
    CHECK(seats.driver(rudy, 2) == k_no_player);
    CHECK(seats.driver(rudy, k_no_player) == k_no_player);
    // Someone else holds the seat now.
    CHECK(seats.driver(rudy, 3) == 3);
    CHECK(seats.heard(rudy, 3, true));
    CHECK(seats.driver(rudy, 3) == 3);
    seats.drop_player(3);
    CHECK(seats.driver(rudy, k_no_player) == k_no_player);
}

TEST(drive_reset_streams_until_rest_and_cancel_stops_quietly)
{
    DriveOwner o;
    o.moved(0.0, at(0));
    CHECK(o.active());
    CHECK(o.sample(0.0, k_step, false, at(0)) == DriveSend::Stream);
    CHECK(o.sample(1.0, k_step, false, at(0)) == DriveSend::Last);

    o.moved(2.0, at(0));
    o.cancel();
    CHECK(!o.active());
    CHECK(o.sample(3.0, k_step, false, at(0)) == DriveSend::None);
}

TEST(vehicle_messages_reject_bad_values)
{
    CHECK(pose().valid());
    VehiclePoseMsg m = pose();
    m.vehicle = k_no_entity;
    CHECK(!m.valid());
    m = pose();
    m.seq = 0;
    CHECK(!m.valid());
    m = pose();
    m.flags = k_drive_seated | k_drive_pouring | k_drive_boost | k_drive_crashed;
    CHECK(m.valid());
    m.flags = 64;
    CHECK(!m.valid());
    m = pose();
    m.wheels.assign(k_max_vehicle_wheels + 1, WheelAngle{});
    CHECK(!m.valid());
    m = pose();
    m.wheels = {WheelAngle{std::numeric_limits<float>::infinity(), 0.f}};
    CHECK(!decode(encode(m)).has_value());
    m = pose();
    m.rpm = std::numeric_limits<float>::quiet_NaN();
    CHECK(!m.valid());
    m = pose();
    m.hold = std::numeric_limits<float>::quiet_NaN();
    CHECK(!m.valid());
    m = pose();
    m.fuel = 2e6f;
    CHECK(!m.valid());

    CHECK((DuneStageMsg{5, 0}.valid()));
    CHECK((DuneStageMsg{5, k_max_dune_stage}.valid()));
    CHECK(!(DuneStageMsg{0, 1}.valid()));
    CHECK(!(DuneStageMsg{5, -1}.valid()));
    CHECK(!(DuneStageMsg{5, k_max_dune_stage + 1}.valid()));
}

TEST(drive_sends_steering_without_moving)
{
    DriveOwner o;
    DriveSample s = at(0);
    CHECK(o.sample(0.0, k_step, true, s) == DriveSend::Seat);
    s.steer = 0.02f;
    CHECK(o.sample(0.1, k_step, true, s) == DriveSend::None); // too small to show
    s.steer = -1.f;
    CHECK(o.sample(0.2, k_step, true, s) == DriveSend::Stream);
}

TEST(drive_sends_heat_without_moving)
{
    DriveOwner o;
    DriveSample s = at(0);
    CHECK(o.sample(0.0, k_step, true, s) == DriveSend::Seat);
    s.heat = 0.01f;
    CHECK(o.sample(0.1, k_step, true, s) == DriveSend::None);
    s.heat = 0.3f;
    CHECK(o.sample(0.2, k_step, true, s) == DriveSend::Stream);
}

TEST(vehicle_pose_carries_engine_and_wheels)
{
    VehiclePoseMsg m = pose();
    m.flags |= k_drive_boost;
    m.rpm = 2400.f;
    m.glow = 0.75f;
    m.wheels = {WheelAngle{-1795.f, 31.5f}, WheelAngle{12.f, -28.f}, WheelAngle{3.f, 0.f}, WheelAngle{4.f, 0.f}};
    const auto back = decode(encode(m));
    CHECK(back.has_value());
    const auto& got = std::get<VehiclePoseMsg>(*back);
    CHECK(got.flags == m.flags);
    CHECK(got.rpm == 2400.f);
    CHECK(got.glow == 0.75f);
    CHECK(got.wheels.size() == 4);
    CHECK(got.wheels[0].spin == -1795.f && got.wheels[0].steer == 31.5f);
    CHECK(got.wheels[1].steer == -28.f);
}

TEST(engine_state_reports_each_change_once)
{
    EngineState e;
    EngineChange c = e.heard(k_drive_moving); // rolling without a driver: the reset button
    CHECK(!c.start && e.idle());
    c = e.heard(k_drive_seated | k_drive_moving);
    CHECK(c.start && !c.boost);
    CHECK(!e.heard(k_drive_seated | k_drive_moving).start);
    c = e.heard(k_drive_seated | k_drive_boost);
    CHECK(c.boost && !c.start);
    c = e.heard(k_drive_seated | k_drive_crashed);
    CHECK(c.unboost && c.crash);
    CHECK(!e.heard(k_drive_seated | k_drive_crashed).crash);
    c = e.heard(k_drive_seated);
    CHECK(c.fix && !c.stop);
    c = e.heard(k_drive_boost); // got out; a boost without a driver doesn't count
    CHECK(c.stop && !c.boost);
    CHECK(e.idle());
}

TEST(engine_state_end_turns_everything_off)
{
    EngineState e;
    e.heard(k_drive_seated | k_drive_boost | k_drive_crashed);
    const EngineChange c = e.end();
    CHECK(c.stop && c.unboost && c.fix);
    CHECK(e.idle());
    const EngineChange again = e.end();
    CHECK(!again.stop && !again.unboost && !again.fix);
}
