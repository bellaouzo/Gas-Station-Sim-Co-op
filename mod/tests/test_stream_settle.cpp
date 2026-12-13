#include "Check.h"
#include "core/sync/StreamSettle.h"
#include "core/sync/WashMeasure.h"

using namespace gsscoop::core;

TEST(stream_settle_sends_the_resting_value_once_more)
{
    StreamSettle s;
    CHECK(s.event() == Channel::Reliable);
    CHECK(!s.settled(10.0)); // an event already arrives
    CHECK(s.moving(10.0) == Channel::Unreliable);
    CHECK(s.moving(10.25) == Channel::Unreliable);
    CHECK(!s.settled(10.25 + StreamSettle::k_quiet - 0.125));
    CHECK(s.settled(10.25 + StreamSettle::k_quiet));
    CHECK(!s.settled(20.0)); // once
}

TEST(stream_settle_an_event_after_moves_needs_no_resend)
{
    StreamSettle s;
    s.moving(1.0);
    CHECK(s.event() == Channel::Reliable);
    CHECK(!s.settled(5.0));
}

TEST(stream_settle_tells_a_lone_change_from_a_run)
{
    StreamSettle s(0.5);
    CHECK(s.changed(1.0) == Channel::Reliable);
    CHECK(!s.settled(3.0));
    CHECK(s.changed(4.0) == Channel::Reliable); // long after the last: on its own again
    CHECK(s.changed(4.25) == Channel::Unreliable);
    CHECK(s.changed(4.5) == Channel::Unreliable);
    CHECK(!s.settled(4.75));
    CHECK(s.settled(5.0));
    CHECK(s.changed(5.0) == Channel::Reliable); // the run before it ended at 4.5
    s.changed(5.25);
    s.reset();
    CHECK(!s.settled(9.0));
    CHECK(s.changed(9.1) == Channel::Reliable);
}

TEST(stream_set_keeps_one_stream_per_key)
{
    StreamSet<int> set(1.0);
    CHECK(set.changed(1, 0.0) == Channel::Reliable);
    CHECK(set.changed(2, 0.5) == Channel::Reliable); // the other key's first
    CHECK(set.changed(1, 0.5) == Channel::Unreliable);
    CHECK(set.moving(3, 0.75) == Channel::Unreliable);
    CHECK(set.settled(1.0).empty());
    CHECK((set.settled(1.5) == std::vector<int>{1}));
    set.forget(3);
    CHECK(set.settled(5.0).empty());
    set.moving(2, 6.0);
    CHECK(set.event(2) == Channel::Reliable);
    set.moving(1, 6.0);
    set.clear();
    CHECK(set.settled(9.0).empty());
}

TEST(seq_gate_drops_what_is_not_newer)
{
    SeqGate<int> gate;
    CHECK(!gate.newer(1, 0)); // numbers start at 1
    CHECK(gate.newer(1, 5));
    CHECK(!gate.newer(1, 5));
    CHECK(!gate.newer(1, 4)); // a moving value that landed after the resting one
    CHECK(gate.newer(1, 6));
    CHECK(gate.newer(2, 1)); // another source counts on its own
    gate.forget(1);
    CHECK(gate.newer(1, 1)); // a player who came back starts over
    gate.clear();
    CHECK(gate.newer(2, 1));
}

TEST(wash_measure_only_measures_after_strokes)
{
    WashMeasure m;
    CHECK(m.waiting().empty());
    CHECK(!m.due(7, 10, 100.0)); // no strokes: nothing changed
    m.stroked(7, 100.0);
    CHECK((m.waiting() == std::vector<NetId>{7}));
    CHECK(!m.due(7, 10, 100.0 + WashMeasure::k_interval - 0.1)); // the first waits an interval too
    CHECK(m.due(7, 10, 100.0 + WashMeasure::k_interval));
    CHECK(m.waiting().empty());
    CHECK(!m.due(7, 10, 200.0)); // the pistol held but not spraying
    m.stroked(k_no_entity, 200.0);
    CHECK(m.waiting().empty());
}

TEST(wash_measure_keeps_its_interval_and_shortens_it_near_the_finish)
{
    WashMeasure m;
    m.stroked(7, 0.0);
    CHECK(m.due(7, 0, 2.0));
    m.stroked(7, 2.1);
    CHECK(!m.due(7, 40, 3.5));
    m.stroked(7, 3.5);
    CHECK(m.due(7, 40, 4.0));
    m.stroked(7, 4.1);
    CHECK(!m.due(7, WashMeasure::k_close_percent, 4.5));
    CHECK(m.due(7, WashMeasure::k_close_percent, 5.0)); // close to done: sooner
    m.stroked(7, 5.1);
    m.stroked(8, 5.1);          // each car has its own clock
    CHECK(!m.due(7, 100, 9.0)); // already clean
    CHECK((m.waiting() == std::vector<NetId>{8}));
    CHECK(m.due(8, 0, 7.1));
    m.stroked(8, 7.2);
    m.forget(8);
    CHECK(m.waiting().empty());
    m.stroked(7, 9.0);
    m.reset();
    CHECK(m.waiting().empty());
}
