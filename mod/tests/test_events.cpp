#include "Check.h"
#include "core/sync/EventSync.h"

using namespace gsscoop::core;

namespace
{

const std::string k_storm = "/Game/Blueprints/Events/Events/Event_SandstormSpawn.Event_SandstormSpawn_C";

RunningEvent storm(std::int32_t end_hour)
{
    return RunningEvent{k_storm, EventClock{3, 10, 0, 0.4f}, EventClock{3, end_hour, 30, 0.5f}};
}

} // namespace

TEST(event_host_reports_starts_and_ends_but_not_clock_ticks)
{
    EventHost host;
    CHECK(!host.update({}));
    const auto started = host.update({storm(12)});
    CHECK(started && started->running.size() == 1 && started->running[0].max.hours == 12);
    RunningEvent later = storm(12);
    later.current.minutes = 5;
    CHECK(!host.update({later}));
    CHECK(host.snapshot().running[0].current.minutes == 5);
    const auto ended = host.update({});
    CHECK(ended && ended->running.empty());
    CHECK(host.snapshot().running.empty());
}

TEST(event_client_waits_for_the_host_list)
{
    EventClient client;
    auto plan = client.plan({k_storm}, {k_storm}, 0.0);
    CHECK(plan.start.empty() && plan.end.empty() && plan.force.empty());
    client.on_events(GameEventsMsg{});
    plan = client.plan({k_storm}, {k_storm}, 1.0);
    CHECK(plan.start.empty() && plan.end.size() == 1 && plan.end[0] == k_storm);
}

TEST(event_client_starts_a_missing_event_a_few_times_at_most)
{
    EventClient client;
    client.on_events(GameEventsMsg{{storm(12)}});
    for (int i = 0; i < EventClient::k_max_starts; ++i)
    {
        const auto plan = client.plan({}, {}, i);
        CHECK(plan.start.size() == 1 && plan.start[0].max.hours == 12);
    }
    CHECK(client.plan({}, {}, 5.0).start.empty());
    CHECK(client.plan({k_storm}, {k_storm}, 6.0).start.empty());
    client.on_events(GameEventsMsg{});
    client.on_events(GameEventsMsg{{storm(14)}});
    CHECK(client.plan({}, {}, 7.0).start.size() == 1);
}

TEST(event_client_leaves_a_running_event_alone)
{
    EventClient client;
    client.on_events(GameEventsMsg{{storm(12)}});
    const auto plan = client.plan({k_storm}, {k_storm}, 0.0);
    CHECK(plan.start.empty() && plan.end.empty() && plan.force.empty());
}

TEST(event_client_ends_what_the_host_dropped_at_once)
{
    EventClient client;
    client.on_events(GameEventsMsg{{storm(12)}});
    CHECK(client.plan({}, {}, 0.0).start.size() == 1);
    CHECK(client.plan({k_storm}, {k_storm}, 1.0).end.empty());
    client.on_events(GameEventsMsg{});
    // Ending by itself already, so not running and not seen here: it is still ended, once.
    auto plan = client.plan({}, {}, 2.0);
    CHECK(plan.end.size() == 1 && plan.end[0] == k_storm);
    CHECK(client.plan({}, {}, 3.0).end.empty());
    client.on_events(GameEventsMsg{});
    CHECK(client.plan({}, {}, 4.0).end.empty());
}

TEST(event_client_ends_a_started_event_the_host_never_listed_again)
{
    EventClient client;
    client.on_events(GameEventsMsg{{storm(12)}});
    client.on_events(GameEventsMsg{{storm(12)}});
    CHECK(client.plan({}, {}, 0.0).start.size() == 1);
    client.on_events(GameEventsMsg{});
    const auto plan = client.plan({}, {}, 1.0);
    CHECK(plan.end.size() == 1);
}

TEST(event_client_forces_an_ended_event_that_stays)
{
    EventClient client;
    client.on_events(GameEventsMsg{{storm(12)}});
    CHECK(client.plan({k_storm}, {k_storm}, 0.0).force.empty());
    client.on_events(GameEventsMsg{});
    // Ending (Finish set): no longer running, but the event and its storm are still here.
    auto plan = client.plan({}, {k_storm}, 1.0);
    CHECK(plan.end.size() == 1 && plan.force.empty());
    CHECK(client.plan({}, {k_storm}, 1.0 + EventClient::k_end_grace - 0.5).force.empty());
    plan = client.plan({}, {k_storm}, 1.0 + EventClient::k_end_grace);
    CHECK(plan.force.size() == 1 && plan.force[0] == k_storm);
    CHECK(client.plan({}, {k_storm}, 2.0 + EventClient::k_end_grace).force.empty());
    CHECK(client.plan({}, {k_storm}, 1.0 + 2 * EventClient::k_end_grace).force.size() == 1);
}

TEST(event_client_lets_an_ending_finish_by_itself)
{
    EventClient client;
    client.on_events(GameEventsMsg{{storm(12)}});
    client.on_events(GameEventsMsg{});
    CHECK(client.plan({k_storm}, {k_storm}, 0.0).end.size() == 1);
    CHECK(client.plan({}, {k_storm}, 5.0).force.empty());
    CHECK(client.plan({}, {}, 10.0).force.empty());
    // Gone in between, so the wait starts again if it ever shows up.
    CHECK(client.plan({}, {k_storm}, 30.0).force.empty());
    client.on_events(GameEventsMsg{{storm(12)}});
    CHECK(client.plan({k_storm}, {k_storm}, 60.0).force.empty());
}

TEST(ruin_host_sends_only_changes_in_any_order)
{
    RuinHost host;
    const auto first = host.update({7, 3});
    CHECK(first && first->with_ruin == std::vector<NetId>({3, 7}));
    CHECK(!host.update({3, 7, 7}));
    const auto dug = host.update({7});
    CHECK(dug && dug->with_ruin == std::vector<NetId>({7}));
    CHECK(host.snapshot().with_ruin.size() == 1);
}

TEST(ruin_client_spawns_missing_and_removes_extra)
{
    RuinClient client;
    CHECK(client.plan({{3, false}, {7, true}}).spawn.empty());
    client.on_state(RuinStateMsg{{3}});
    const auto plan = client.plan({{3, false}, {7, true}, {9, false}});
    CHECK(plan.spawn == std::vector<NetId>({3}));
    CHECK(plan.remove == std::vector<NetId>({7}));
}

TEST(ruin_client_gives_up_on_a_spawner_that_wont_spawn)
{
    RuinClient client;
    client.on_state(RuinStateMsg{{3}});
    for (int i = 0; i < RuinClient::k_max_spawns; ++i)
    {
        CHECK(client.plan({{3, false}}).spawn.size() == 1);
    }
    CHECK(client.plan({{3, false}}).spawn.empty());
    client.on_state(RuinStateMsg{{}});
    client.on_state(RuinStateMsg{{3}});
    CHECK(client.plan({{3, false}}).spawn.size() == 1);
}

TEST(event_messages_reject_bad_values)
{
    CHECK(!(RuinStateMsg{{3, k_no_entity}}.valid()));
    CHECK(!(RunningEvent{"", {}, {}}.valid()));
    CHECK(!(EventClock{-1, 0, 0, 0.f}.valid()));
}
