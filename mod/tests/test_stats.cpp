#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/StatsSync.h"

#include <cmath>
#include <limits>

using namespace gsscoop::core;

namespace
{

constexpr std::uint8_t k_cash = 0;
constexpr std::uint8_t k_throw = 4;
constexpr std::uint8_t k_spent = 6;

CounterReading reading(float cash, float throw_record, float spent)
{
    CounterReading r{};
    r[k_cash] = cash;
    r[k_throw] = throw_record;
    r[k_spent] = spent;
    return r;
}

} // namespace

TEST(stats_first_reading_is_the_baseline)
{
    StatsSync sync;
    CHECK(sync.local_changes(reading(100.f, 5.f, 40.f)).empty());
    CHECK(sync.local_changes(reading(100.f, 5.f, 40.f)).empty());
}

TEST(stats_sums_report_the_delta_and_records_the_new_value)
{
    StatsSync sync;
    sync.local_changes(reading(100.f, 5.f, 40.f));
    const auto changes = sync.local_changes(reading(100.f, 7.5f, 52.5f));
    CHECK_EQ(changes.size(), std::size_t{2});
    CHECK_EQ(changes[0].counter, k_throw);
    CHECK_EQ(changes[0].value, 7.5f);
    CHECK_EQ(changes[1].counter, k_spent);
    CHECK_EQ(changes[1].value, 12.5f);
    CHECK(sync.local_changes(reading(100.f, 7.5f, 52.5f)).empty());
}

TEST(stats_a_lower_record_is_not_reported)
{
    StatsSync sync;
    sync.local_changes(reading(0.f, 9.f, 0.f));
    CHECK(sync.local_changes(reading(0.f, 3.f, 0.f)).empty());
}

TEST(stats_host_values_written_here_are_not_reported_back)
{
    StatsSync sync;
    sync.local_changes(reading(100.f, 5.f, 40.f));
    sync.set_known(k_cash, 250.f);
    CHECK(sync.local_changes(reading(250.f, 5.f, 40.f)).empty());
    const auto changes = sync.local_changes(reading(262.f, 5.f, 40.f));
    CHECK_EQ(changes.size(), std::size_t{1});
    CHECK_EQ(changes[0].value, 12.f);
}

TEST(stats_missing_counters_are_skipped)
{
    StatsSync sync;
    CounterReading r{};
    r[k_cash] = 10.f;
    sync.local_changes(r);
    r[k_spent] = 99.f; // first readable reading is a baseline
    CHECK(sync.local_changes(r).empty());
    r[k_cash].reset();
    CHECK(sync.local_changes(r).empty());
    r[k_cash] = 15.f;
    CHECK_EQ(sync.local_changes(r).size(), std::size_t{1});
}

TEST(stats_host_sends_only_on_change)
{
    StatsSync sync;
    const auto first = sync.host_changed(reading(1.f, 2.f, 3.f));
    CHECK(first.has_value());
    CHECK_EQ(first->size(), std::size_t{3});
    CHECK(!sync.host_changed(reading(1.f, 2.f, 3.f)));
    CHECK(sync.host_changed(reading(1.f, 2.f, 4.f)).has_value());
    sync.reset();
    CHECK(sync.host_changed(reading(1.f, 2.f, 4.f)).has_value());
    CHECK_EQ(StatsSync::all(reading(1.f, 2.f, 4.f)).size(), std::size_t{3});
}

TEST(stats_merge_adds_sums_and_keeps_the_larger_record)
{
    CHECK_EQ(StatsSync::merge(k_cash, 100.f, 12.5f).value(), 112.5f);
    CHECK_EQ(StatsSync::merge(k_cash, 100.f, -20.f).value(), 80.f);
    CHECK_EQ(StatsSync::merge(k_throw, 30.f, 25.f).value(), 30.f);
    CHECK_EQ(StatsSync::merge(k_throw, 30.f, 42.f).value(), 42.f);
}

TEST(stats_merge_rejects_bad_changes)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(!StatsSync::merge(k_cash, 100.f, nan));
    CHECK(!StatsSync::merge(k_cash, 100.f, 0.f));
    CHECK(!StatsSync::merge(k_cash, 100.f, 1e9f));
    CHECK(!StatsSync::merge(k_throw, 30.f, -1.f));
    CHECK(!StatsSync::merge(static_cast<std::uint8_t>(k_station_counters.size()), 0.f, 1.f));
}

TEST(stats_messages_reject_bad_values)
{
    CHECK((StationTotalsMsg{}).valid());
    CHECK(!(StationTotalsMsg{{{k_cash, 1.f}, {k_cash, 2.f}}}).valid());
    CHECK(!(StationTotalsMsg{{{k_cash, std::numeric_limits<float>::infinity()}}}).valid());
    CHECK(!(StationTotalsMsg{{{40, 1.f}}}).valid());
    CHECK(!(StationChangesMsg{}).valid());
    CHECK((StationChangesMsg{{{k_spent, -3.f}}}).valid());
    CHECK((StatAddedMsg{1, 1.f}).valid());
    CHECK(!(StatAddedMsg{27, 1.f}).valid());
    CHECK(!(StatAddedMsg{1, 0.f}).valid());
    CHECK(!(StatAddedMsg{1, std::nanf("")}).valid());
    CHECK(!(StatAddedMsg{1, 2e6f}).valid());
}

TEST(stats_message_directions)
{
    CHECK(direction_of<StationTotalsMsg>() == Direction::ToClient);
    CHECK(direction_of<StationChangesMsg>() == Direction::ToHost);
    CHECK(direction_of<StatAddedMsg>() == Direction::ToHost);
}

TEST(stats_messages_round_trip)
{
    const Message msg = StationChangesMsg{{{k_cash, 12.5f}, {k_throw, 31.f}}};
    const auto back = decode(encode(msg));
    CHECK(back.has_value());
    const auto& changes = std::get<StationChangesMsg>(*back).changes;
    CHECK_EQ(changes.size(), std::size_t{2});
    CHECK_EQ(changes[1].value, 31.f);
}
