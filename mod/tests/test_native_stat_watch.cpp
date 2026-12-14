#include "Check.h"
#include "core/sync/NativeStatWatch.h"

#include <limits>

using namespace gsscoop::core;

namespace
{

constexpr std::uint8_t k_fuel_served = 1;
constexpr std::uint8_t k_tip_times = 2;
constexpr std::uint8_t k_money_earned = 10;

StatValues counts(float fuel, float tips, float money)
{
    StatValues v{};
    v[k_fuel_served] = fuel;
    v[k_tip_times] = tips;
    v[k_money_earned] = money;
    return v;
}

} // namespace

TEST(native_stat_watch_sends_a_rise_the_hook_missed)
{
    NativeStatWatch watch;
    CHECK(!watch.active());
    watch.begin(counts(7.f, 3.f, 500.f));
    CHECK(watch.active());
    const auto adds = watch.end(counts(7.f, 4.f, 540.f));
    CHECK(!watch.active());
    CHECK_EQ(adds.size(), std::size_t{1});
    CHECK_EQ(adds[0].stat, k_tip_times);
    CHECK_EQ(adds[0].amount, 1.f);
}

TEST(native_stat_watch_leaves_hooked_adds_to_the_hook)
{
    NativeStatWatch watch;
    watch.begin(counts(7.f, 3.f, 0.f));
    watch.on_hooked(k_fuel_served, 1.f);
    watch.on_hooked(k_tip_times, 1.f);
    const auto adds = watch.end(counts(8.f, 5.f, 0.f));
    CHECK_EQ(adds.size(), std::size_t{1});
    CHECK_EQ(adds[0].stat, k_tip_times);
    CHECK_EQ(adds[0].amount, 1.f);
}

TEST(native_stat_watch_ignores_drops_station_stats_and_unread_counts)
{
    NativeStatWatch watch;
    StatValues before = counts(7.f, 3.f, 500.f);
    StatValues after = counts(6.f, 3.f, 900.f);
    before[4] = std::nullopt;
    after[4] = 2.f;
    after[5] = std::numeric_limits<float>::infinity();
    before[5] = 1.f;
    watch.begin(before);
    CHECK(watch.end(after).empty());
}

TEST(native_stat_watch_reads_only_the_outermost_call)
{
    NativeStatWatch watch;
    watch.begin(counts(0.f, 3.f, 0.f));
    watch.begin(counts(0.f, 9.f, 0.f));
    CHECK(watch.end(counts(0.f, 9.f, 0.f)).empty());
    CHECK(watch.active());
    const auto adds = watch.end(counts(0.f, 4.f, 0.f));
    CHECK_EQ(adds.size(), std::size_t{1});
    CHECK_EQ(adds[0].amount, 1.f);
    CHECK(watch.end(counts(0.f, 9.f, 0.f)).empty());
}

TEST(native_stat_watch_reset_drops_an_unfinished_call)
{
    NativeStatWatch watch;
    watch.begin(counts(0.f, 3.f, 0.f));
    watch.on_hooked(k_tip_times, 5.f);
    watch.reset();
    CHECK(!watch.active());
    watch.on_hooked(k_tip_times, 1.f);
    watch.begin(counts(0.f, 3.f, 0.f));
    const auto adds = watch.end(counts(0.f, 4.f, 0.f));
    CHECK_EQ(adds.size(), std::size_t{1});
    CHECK_EQ(adds[0].amount, 1.f);
}
