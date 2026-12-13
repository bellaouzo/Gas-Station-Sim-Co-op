#include "Check.h"
#include "core/protocol/GarageMessages.h"
#include "core/sync/GarageCredits.h"

using namespace gsscoop::core;

namespace
{

constexpr std::uint8_t ok = 0;
constexpr std::uint8_t bad = k_part_broken | k_part_needs_fixing;
constexpr std::uint8_t fixed = k_part_needs_fixing;
constexpr NetId k_car = 40;

} // namespace

TEST(garage_credits_every_client_who_fixed_a_part)
{
    GarageCredits credits;
    credits.fixed(k_car, 0, 3);
    credits.fixed(k_car, 2, 2);
    credits.fixed(k_car, 3, 3);
    const auto split = credits.split(k_car, Bytes{fixed, ok, fixed, fixed});
    CHECK_EQ(split.clients.size(), std::size_t{2});
    CHECK_EQ(split.clients[0], PlayerId{2});
    CHECK_EQ(split.clients[1], PlayerId{3});
    CHECK(!split.host_keeps);
}

TEST(garage_credits_a_part_fixed_without_a_client_is_the_hosts)
{
    GarageCredits credits;
    credits.fixed(k_car, 0, 2);
    const auto split = credits.split(k_car, Bytes{fixed, fixed});
    CHECK_EQ(split.clients.size(), std::size_t{1});
    CHECK(split.host_keeps);
}

TEST(garage_credits_a_job_nobody_else_touched_stays_the_hosts)
{
    GarageCredits credits;
    const auto split = credits.split(k_car, Bytes{fixed, ok});
    CHECK(split.clients.empty());
    CHECK(split.host_keeps);
    credits.fixed(k_car + 1, 0, 2);
    CHECK(credits.split(k_car, Bytes{fixed}).clients.empty());
}

TEST(garage_credits_parts_still_broken_leave_the_host_its_count)
{
    GarageCredits credits;
    credits.fixed(k_car, 0, 2);
    const auto split = credits.split(k_car, Bytes{fixed, bad});
    CHECK_EQ(split.clients.size(), std::size_t{1});
    CHECK(split.host_keeps);
    // A record for a part the job didn't need (or one put back to broken) credits nobody.
    credits.fixed(k_car, 1, 3);
    credits.fixed(k_car, 2, 3);
    const auto again = credits.split(k_car, Bytes{fixed, bad, ok});
    CHECK_EQ(again.clients.size(), std::size_t{1});
    CHECK_EQ(again.clients[0], PlayerId{2});
}

TEST(garage_credits_a_player_who_left_is_credited_nothing)
{
    GarageCredits credits;
    credits.fixed(k_car, 0, 2);
    credits.fixed(k_car, 1, 3);
    credits.drop_player(3);
    const auto split = credits.split(k_car, Bytes{fixed, fixed});
    CHECK_EQ(split.clients.size(), std::size_t{1});
    CHECK_EQ(split.clients[0], PlayerId{2});
    CHECK(!split.host_keeps);
    credits.drop_player(2);
    const auto none = credits.split(k_car, Bytes{fixed, fixed});
    CHECK(none.clients.empty());
    CHECK(none.host_keeps);
}

TEST(garage_credits_forget_and_bad_records)
{
    GarageCredits credits;
    credits.fixed(k_no_entity, 0, 2);
    credits.fixed(k_car, 0, k_no_player);
    CHECK_EQ(credits.size(), std::size_t{0});
    credits.fixed(k_car, 0, 2);
    CHECK_EQ(credits.size(), std::size_t{1});
    credits.forget(k_car);
    CHECK_EQ(credits.size(), std::size_t{0});
    CHECK(credits.split(k_car, Bytes{fixed}).host_keeps);
}
