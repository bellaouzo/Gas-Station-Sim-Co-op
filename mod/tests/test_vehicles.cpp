#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/DriveOwner.h"

#include <cmath>
#include <limits>

using namespace gsscoop::core;

namespace
{

constexpr double k_step = 0.05;

DriveSample at(float x, float hold = 0.f, std::uint8_t flags = 0)
{
    return DriveSample{Vec3{x, 0.f, 0.f}, Rot3{}, hold, flags};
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
    CHECK(o.sample(0.1, k_step, true, at(0)) == DriveSend::Stream);
    CHECK(o.sample(0.12, k_step, true, at(50)) == DriveSend::None); // within the interval
    CHECK(o.sample(0.2, k_step, true, at(100)) == DriveSend::Stream);
    // Got out while still rolling: keeps streaming until it has stood still.
    CHECK(o.sample(0.3, k_step, false, at(150)) == DriveSend::Stream);
    CHECK(o.active());
    double t = 0.35;
    DriveSend last = DriveSend::None;
    for (; t < 2.0 && last != DriveSend::Last; t += k_step)
    {
        last = o.sample(t, k_step, false, at(150));
    }
    CHECK(last == DriveSend::Last);
    CHECK(t > 0.3 + RestDetector::k_still_for);
    CHECK(!o.active());
    CHECK(o.sample(t + 1.0, k_step, false, at(150)) == DriveSend::None);
}

TEST(drive_sends_arm_and_flag_changes_without_moving)
{
    DriveOwner o;
    CHECK(o.sample(0.0, k_step, true, at(0)) == DriveSend::Stream);
    CHECK(o.sample(0.1, k_step, true, at(0, 0.5f)) == DriveSend::None); // under a centimetre
    CHECK(o.sample(0.2, k_step, true, at(0, 5.f)) == DriveSend::Stream);
    CHECK(o.sample(0.3, k_step, true, at(0, 5.f, k_drive_full)) == DriveSend::Stream);
    CHECK(o.sample(0.4, k_step, true, at(0, 5.f, k_drive_full)) == DriveSend::None);
    CHECK(o.sample(1.5, k_step, true, at(0, 5.f, k_drive_full)) == DriveSend::Stream); // keepalive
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
    m.flags = 4;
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
