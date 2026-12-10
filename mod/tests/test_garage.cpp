#include "Check.h"
#include "core/sync/GarageSync.h"

using namespace gsscoop::core;

namespace
{

constexpr std::uint8_t ok = 0;                                    // a part the job doesn't touch
constexpr std::uint8_t bad = k_part_broken | k_part_needs_fixing; // to repair
constexpr std::uint8_t fixed = k_part_needs_fixing;               // repaired

GarageCarMsg car_msg(NetId vehicle, Bytes parts, NetId lift = k_no_entity, std::uint8_t flags = 0)
{
    return GarageCarMsg{vehicle, lift, flags, std::move(parts)};
}

} // namespace

TEST(garage_host_sends_on_change_only)
{
    GarageHost host;
    const GarageCar car{k_no_entity, 0, {ok, bad, ok}};
    CHECK(host.observe(7, car).has_value());
    CHECK(!host.observe(7, car).has_value());
    GarageCar lifted{9, k_garage_on_lift | k_garage_lifted, {ok, bad, ok}};
    const auto msg = host.observe(7, lifted);
    CHECK(msg.has_value() && msg->lift == 9 && msg->flags == (k_garage_on_lift | k_garage_lifted));
    CHECK(host.snapshot().size() == 1);
    const auto gone = host.keep_only({});
    CHECK(gone.size() == 1 && gone[0] == 7 && host.size() == 0);
}

TEST(garage_msg_validates)
{
    CHECK(car_msg(3, {ok, bad, fixed}).valid());
    CHECK(!car_msg(k_no_entity, {ok}).valid());
    CHECK(!car_msg(3, {ok, 8}).valid());
    CHECK(car_msg(3, {ok, bad | k_part_busy}).valid());
    CHECK(!car_msg(3, {}, 5, 0).valid()); // a lift without the flag
    CHECK(!car_msg(3, {}, k_no_entity, k_garage_on_lift).valid());
    CHECK(car_msg(3, {}, 5, k_garage_on_lift).valid());
    CHECK(!car_msg(3, {}, k_no_entity, 8).valid());
    CHECK(!car_msg(3, Bytes(k_max_car_parts + 1, ok)).valid());
}

TEST(garage_client_sets_the_replica_to_the_host_parts)
{
    GarageClient client;
    client.on_msg(car_msg(4, {bad, ok, bad}));
    // the replica rolled its own: part 1 broken, parts 0 and 2 fine
    const auto plan = client.plan(4, 100, {ok, bad, ok});
    CHECK(plan.report.empty());
    CHECK(plan.set.size() == 3);
    CHECK(plan.set[0].part == 0 && plan.set[0].state == bad);
    CHECK(plan.set[1].part == 1 && plan.set[1].state == ok);
    // once it matches there is nothing to do
    const auto again = client.plan(4, 100, {bad, ok, bad});
    CHECK(again.set.empty() && again.report.empty());
}

TEST(garage_client_reports_a_part_fixed_here)
{
    GarageClient client;
    client.on_msg(car_msg(4, {bad, ok}));
    client.plan(4, 100, {bad, ok});
    // this player fixed part 0
    const auto plan = client.plan(4, 100, {fixed, ok});
    CHECK(plan.report.size() == 1 && plan.report[0] == 0);
    CHECK(plan.set.empty()); // not put back while the host decides
    CHECK(client.plan(4, 100, {fixed, ok}).report.empty());
    // the host fixed it too
    client.on_msg(car_msg(4, {fixed, ok}));
    const auto after = client.plan(4, 100, {fixed, ok});
    CHECK(after.set.empty() && after.report.empty());
}

TEST(garage_client_puts_a_denied_fix_back)
{
    GarageClient client;
    client.on_msg(car_msg(4, {bad}));
    client.plan(4, 100, {bad});
    CHECK(client.plan(4, 100, {fixed}).report.size() == 1);
    client.report_done(4, 0, false);
    const auto plan = client.plan(4, 100, {fixed});
    CHECK(plan.set.size() == 1 && plan.set[0].state == bad);
}

TEST(garage_client_copies_needs_fixing_too)
{
    GarageClient client;
    client.on_msg(car_msg(4, {fixed}));
    // broken on neither, but only the host's part is one the job covers
    const auto plan = client.plan(4, 100, {ok});
    CHECK(plan.report.empty());
    CHECK(plan.set.size() == 1 && plan.set[0].state == fixed);
}

TEST(garage_client_new_replica_is_not_a_fix)
{
    GarageClient client;
    client.on_msg(car_msg(4, {bad, bad}));
    client.plan(4, 100, {bad, bad});
    // the replica was respawned with nothing broken: it is set again, not reported
    const auto plan = client.plan(4, 101, {ok, ok});
    CHECK(plan.report.empty());
    CHECK(plan.set.size() == 2);
}

TEST(garage_client_handles_a_size_mismatch)
{
    GarageClient client;
    client.on_msg(car_msg(4, {bad, ok, bad}));
    const auto plan = client.plan(4, 100, {ok, ok});
    CHECK(plan.size_mismatch);
    CHECK(plan.set.size() == 1 && plan.set[0].part == 0);
    client.on_gone(4);
    CHECK(client.size() == 0 && client.plan(4, 100, {ok}).set.empty());
}

TEST(garage_fixers_track_one_part_per_player)
{
    GarageFixers fixers;
    CHECK(fixers.set(2, 7, 1));
    CHECK(!fixers.set(2, 7, 1));
    CHECK(fixers.set(3, 7, 4));
    CHECK(fixers.parts(7) == std::set<std::size_t>({1, 4}));
    CHECK(fixers.set(2, 7, k_no_part));
    CHECK(fixers.parts(7) == std::set<std::size_t>({4}));
    fixers.drop_player(3);
    CHECK(fixers.parts(7).empty());
    fixers.set(2, 8, 0);
    fixers.drop_vehicle(8);
    CHECK(fixers.size() == 0);
}

TEST(garage_client_keeps_busy_parts_apart)
{
    Bytes parts{ok, bad, bad};
    mark_busy(parts, {1, 9});
    CHECK(parts[1] == (bad | k_part_busy) && parts[2] == bad);
    GarageClient client;
    client.on_msg(car_msg(4, parts));
    CHECK(client.busy(4) == std::set<std::size_t>({1}));
    CHECK(client.host(4)->parts[1] == bad);
    // a busy part is not a difference to set
    const auto plan = client.plan(4, 100, {ok, bad, bad});
    CHECK(plan.set.empty());
    CHECK(garage_car_text(GarageCar{k_no_entity, 0, parts}) == "2 of 3 parts broken, 1 being repaired");
}
