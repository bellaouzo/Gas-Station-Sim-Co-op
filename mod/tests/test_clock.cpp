#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/ClockSync.h"

using namespace gsscoop::core;

TEST(clock_total_minutes_counts_days_and_hours)
{
    CHECK_EQ(total_minutes({0, 0, 0}), std::int64_t{0});
    CHECK_EQ(total_minutes({0, 23, 59}), std::int64_t{1439});
    CHECK_EQ(total_minutes({202, 1, 5}), std::int64_t{202 * 1440 + 65});
}

TEST(clock_host_reports_each_minute_once)
{
    ClockSync s;
    CHECK(s.minute_changed({5, 10, 0}));
    CHECK(!s.minute_changed({5, 10, 0}));
    CHECK(s.minute_changed({5, 10, 1}));
    s.reset();
    CHECK(s.minute_changed({5, 10, 1}));
}

TEST(clock_client_snaps_only_on_real_drift)
{
    CHECK(!ClockSync::needs_snap({5, 10, 0}, {5, 10, 1}));
    CHECK(ClockSync::needs_snap({5, 10, 0}, {5, 10, 2}));
    CHECK(ClockSync::needs_snap({5, 23, 59}, {7, 0, 0}));
    CHECK(!ClockSync::needs_snap({5, 23, 59}, {6, 0, 0})); // midnight is one minute, not a day
}

TEST(clock_repeated_snaps_are_reported_once)
{
    ClockSync s;
    CHECK(!s.snapped(0.0));
    CHECK(!s.snapped(30.0));
    CHECK(s.snapped(35.0));
    CHECK(!s.snapped(36.0));
}

TEST(clock_timesync_roundtrips_and_rejects_bad_values)
{
    const TimeSyncMsg m{202, 23, 59, 2399.5f, 2399.0f, 0.75f};
    const auto back = decode(encode(m));
    CHECK(back.has_value());
    const auto& t = std::get<TimeSyncMsg>(*back);
    CHECK(t.days == 202 && t.hours == 23 && t.minutes == 59 && t.time_of_day == 2399.5f &&
          t.sky_internal_time == 0.75f);
    CHECK(!decode(encode(TimeSyncMsg{1, 24, 0, 0.f, 0.f, 0.f})).has_value());
    CHECK(!decode(encode(TimeSyncMsg{1, 0, 60, 0.f, 0.f, 0.f})).has_value());
}
