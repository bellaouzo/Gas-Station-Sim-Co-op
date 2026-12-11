#include "Check.h"
#include "core/sync/VehicleCall.h"

using namespace gsscoop::core;
using Step = VehicleCall::Step;

TEST(vehicle_call_queues_once_and_sees_the_spawn)
{
    VehicleCall c;
    CHECK(c.update({false, false}, 0.0) == Step::None);
    c.want();
    CHECK(c.update({false, false}, 1.0) == Step::Queue);
    c.queued(1.0);
    CHECK(!c.wanted() && c.waiting());
    CHECK(c.update({true, false}, 1.5) == Step::None);
    CHECK(c.update({false, true}, 3.0) == Step::Spawned);
    CHECK(!c.waiting());
    CHECK(c.update({false, true}, 3.5) == Step::None);
}

TEST(vehicle_call_leaves_a_game_queued_vehicle_alone)
{
    VehicleCall c;
    c.update({true, false}, 0.0);
    c.want();
    CHECK(c.update({true, false}, 0.5) == Step::AlreadyQueued);
    CHECK(!c.wanted());
    CHECK(c.update({true, false}, 1.0) == Step::None);
}

TEST(vehicle_call_waits_for_the_vehicle_on_the_road)
{
    VehicleCall c;
    c.update({false, true}, 0.0);
    c.want();
    CHECK(c.update({false, true}, 0.5) == Step::WaitForRoad);
    CHECK(c.update({false, true}, 1.0) == Step::None);
    CHECK(c.update({false, false}, 60.0) == Step::Queue);
}

TEST(vehicle_call_first_reading_is_no_spawn)
{
    VehicleCall c;
    CHECK(c.update({false, true}, 0.0) == Step::None);
}

TEST(vehicle_call_spawn_clears_a_pending_want)
{
    VehicleCall c;
    c.update({false, false}, 0.0);
    c.want();
    CHECK(c.update({false, true}, 0.5) == Step::Spawned);
    CHECK(!c.wanted());
}

TEST(vehicle_call_retries_after_a_failed_queue)
{
    VehicleCall c;
    c.update({false, false}, 0.0);
    c.want();
    CHECK(c.update({false, false}, 1.0) == Step::Queue);
    c.failed(1.0);
    CHECK(c.update({false, false}, 2.0) == Step::None);
    CHECK(c.update({false, false}, 1.0 + VehicleCall::k_retry_time) == Step::Queue);
}

TEST(vehicle_call_reports_an_entry_that_vanished)
{
    VehicleCall c;
    c.update({false, false}, 0.0);
    c.want();
    c.update({false, false}, 1.0);
    c.queued(1.0);
    CHECK(c.update({false, false}, 2.0) == Step::None);
    CHECK(c.update({false, false}, 1.0 + VehicleCall::k_spawn_grace) == Step::Lost);
    CHECK(c.update({false, false}, 40.0) == Step::None);
}

TEST(vehicle_call_cancel_says_whether_our_entry_waits)
{
    VehicleCall c;
    c.update({false, false}, 0.0);
    c.want();
    CHECK(!c.cancel());
    c.want();
    c.update({false, false}, 1.0);
    c.queued(1.0);
    CHECK(c.cancel());
    CHECK(!c.waiting() && !c.wanted());
}

TEST(vehicle_call_waits_for_a_vehicle_still_in_the_queue)
{
    VehicleCall c;
    c.update({false, false}, 0.0);
    c.want();
    c.update({false, false}, 1.0);
    c.queued(1.0);
    CHECK(c.worth_waiting(1.0));
    CHECK(c.update({true, false}, 91.0) == Step::None);
    CHECK(c.worth_waiting(91.0));
    CHECK(c.in_queue_since() == 1.0);
    CHECK(!c.worth_waiting(1.0 + VehicleCall::k_queue_patience));
}

TEST(vehicle_call_stops_waiting_once_the_queue_is_empty)
{
    VehicleCall c;
    c.update({false, false}, 0.0);
    c.want();
    c.update({false, false}, 1.0);
    c.queued(1.0);
    CHECK(c.update({false, true}, 3.0) == Step::Spawned);
    CHECK(!c.worth_waiting(3.0) && !c.in_queue_since());
}

TEST(vehicle_call_waits_for_a_vehicle_the_game_queued)
{
    VehicleCall c;
    CHECK(!c.worth_waiting(0.0));
    c.update({true, false}, 5.0);
    c.want();
    CHECK(c.update({true, false}, 6.0) == Step::AlreadyQueued);
    CHECK(c.in_queue_since() == 5.0 && !c.queued_at());
    CHECK(c.worth_waiting(100.0));
}
