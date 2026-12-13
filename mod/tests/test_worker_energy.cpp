#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/WorkerEnergy.h"

#include <variant>

using namespace gsscoop::core;

TEST(worker_energy_sends_the_first_reading_and_then_only_changes)
{
    WorkerEnergy host;
    const auto first = host.changed(7, 640, 10.0);
    CHECK(first.has_value());
    CHECK_EQ(first->msg.id, NetId{7});
    CHECK_EQ(first->msg.energy, 640);
    CHECK_EQ(first->msg.seq, std::uint32_t{1});
    CHECK(first->channel == Channel::Reliable);
    CHECK(!host.changed(7, 640, 12.0).has_value());
    CHECK(host.changed(7, 630, 12.0).has_value());
}

TEST(worker_energy_waits_an_interval_per_worker_and_catches_up)
{
    WorkerEnergy host;
    CHECK(host.changed(7, 640, 10.0).has_value());
    CHECK(!host.changed(7, 630, 10.5).has_value());
    CHECK(host.changed(8, 500, 10.5).has_value()); // another worker has its own clock
    const auto later = host.changed(7, 630, 11.0);
    CHECK(later.has_value());
    CHECK_EQ(later->msg.energy, 630);
}

TEST(worker_energy_snapshot_holds_the_last_sent_value_until_forgotten)
{
    WorkerEnergy host;
    host.changed(7, 640, 1.0);
    host.changed(8, 100, 1.0);
    host.changed(7, 600, 5.0);
    const auto snap = host.snapshot();
    CHECK_EQ(snap.size(), std::size_t{2});
    CHECK_EQ(snap[0].energy, 600);
    host.forget(7);
    CHECK_EQ(host.snapshot().size(), std::size_t{1});
    CHECK(host.changed(7, 600, 5.1).has_value()); // a worker that comes back is sent again
}

TEST(worker_energy_client_keeps_the_newest_value_until_applied)
{
    WorkerEnergy client;
    CHECK(client.on_value(WorkerEnergyMsg{7, 640, 1}));
    CHECK(client.on_value(WorkerEnergyMsg{7, 600, 2}));
    CHECK(client.on_value(WorkerEnergyMsg{8, 90, 3}));
    auto todo = client.unapplied();
    CHECK_EQ(todo.size(), std::size_t{2});
    CHECK_EQ(todo[0].energy, 600);
    client.applied(7);
    todo = client.unapplied();
    CHECK_EQ(todo.size(), std::size_t{1});
    CHECK_EQ(todo[0].id, NetId{8});
    CHECK(client.on_value(WorkerEnergyMsg{7, 590, 4})); // a newer host value applies again
    CHECK_EQ(client.unapplied().size(), std::size_t{2});
}

TEST(worker_energy_goes_unreliable_while_it_falls_and_rests_reliable)
{
    WorkerEnergy host;
    CHECK(host.changed(7, 640, 10.0)->channel == Channel::Reliable);
    const auto second = host.changed(7, 639, 11.0);
    CHECK(second.has_value());
    CHECK(second->channel == Channel::Unreliable); // one of a run, the next replaces it
    CHECK(host.changed(7, 638, 12.0)->channel == Channel::Unreliable);
    CHECK(host.changed(8, 500, 12.0)->channel == Channel::Reliable); // another worker's first
    CHECK(host.settled(12.0 + k_worker_energy_quiet - 0.5).empty());
    const auto rest = host.settled(12.0 + k_worker_energy_quiet);
    CHECK_EQ(rest.size(), std::size_t{1});
    CHECK_EQ(rest[0].id, NetId{7});
    CHECK_EQ(rest[0].energy, 638);
    CHECK(rest[0].seq > second->msg.seq);
    CHECK(host.settled(30.0).empty());                               // once
    CHECK_EQ(host.snapshot()[0].seq, rest[0].seq);                   // a joiner gets the same number, not an older one
    CHECK(host.changed(7, 700, 40.0)->channel == Channel::Reliable); // a refill on its own
    host.changed(7, 699, 41.0);
    host.forget(7);
    CHECK(host.settled(60.0).empty());
}

TEST(worker_energy_client_drops_a_value_older_than_the_one_it_has)
{
    WorkerEnergy client;
    CHECK(client.on_value(WorkerEnergyMsg{7, 600, 5}));
    client.applied(7);
    CHECK(client.on_value(WorkerEnergyMsg{7, 610, 4})); // landed late on the other channel
    CHECK(client.unapplied().empty());
    CHECK(client.on_value(WorkerEnergyMsg{7, 590, 6}));
    CHECK_EQ(client.unapplied()[0].energy, 590);
}

TEST(worker_energy_rejects_values_that_cannot_be_right)
{
    WorkerEnergy client;
    CHECK(!client.on_value(WorkerEnergyMsg{k_no_entity, 10}));
    CHECK(!client.on_value(WorkerEnergyMsg{7, -1}));
    CHECK(!client.on_value(WorkerEnergyMsg{7, k_max_worker_energy + 1}));
    CHECK_EQ(client.size(), std::size_t{0});
    CHECK((WorkerEnergyMsg{7, 0}.valid()));
    CHECK((WorkerEnergyMsg{7, k_max_worker_energy}.valid()));
}

TEST(worker_energy_delta_reaches_the_host_value)
{
    CHECK_EQ(energy_delta(640, 100), 540.f);
    CHECK_EQ(energy_delta(100, 640), -540.f);
    CHECK_EQ(energy_delta(5, 5), 0.f);
}

TEST(worker_energy_round_trips_and_goes_to_clients)
{
    const auto back = decode(encode(Message{WorkerEnergyMsg{31, 640}}));
    CHECK(back.has_value());
    const auto* got = std::get_if<WorkerEnergyMsg>(&*back);
    CHECK(got != nullptr);
    CHECK_EQ(got->id, NetId{31});
    CHECK_EQ(got->energy, 640);
    CHECK(direction_of(Message{*got}) == Direction::ToClient);
    CHECK(static_cast<int>(type_of(Message{*got})) == 225);
}
