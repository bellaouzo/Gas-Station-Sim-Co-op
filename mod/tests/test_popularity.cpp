#include "Check.h"
#include "core/sync/CustomerHit.h"
#include "core/sync/PopularitySync.h"

#include <cstdint>

using namespace gsscoop::core;

TEST(popularity_change_round_trips)
{
    const auto bytes = encode_popularity({-1, k_renown_player_littering});
    const auto back = decode_popularity(bytes);
    CHECK(back && back->count == -1 && back->reason == k_renown_player_littering);
    const auto died = decode_popularity(encode_popularity({-2, k_renown_customer_died}));
    CHECK(died && died->count == -2);
}

TEST(popularity_change_refuses_what_the_host_decides)
{
    constexpr std::uint8_t shop_customer_served = 0;
    constexpr std::uint8_t dirty = 13;
    CHECK(!client_caused(shop_customer_served));
    CHECK(!client_caused(dirty));
    CHECK(!decode_popularity(encode_popularity({1, shop_customer_served})));
    CHECK(!decode_popularity(encode_popularity({0, k_renown_player_littering})));
    CHECK(!decode_popularity(encode_popularity({k_max_popularity_change + 1, k_renown_player_littering})));
    CHECK(!decode_popularity(encode_popularity({-k_max_popularity_change - 1, k_renown_player_littering})));
    auto bytes = encode_popularity({-1, k_renown_player_littering});
    bytes.push_back(0);
    CHECK(!decode_popularity(bytes));
}

TEST(popularity_rose_compares_level_then_points)
{
    CHECK(popularity_rose({2, 46}, {2, 47}) == true);
    CHECK(popularity_rose({2, 46}, {2, 45}) == false);
    CHECK(popularity_rose({2, 49}, {3, 0}) == true);
    CHECK(popularity_rose({3, 0}, {2, 49}) == false);
    CHECK(!popularity_rose({2, 46}, {2, 46}));
}

TEST(level_up_watch_skips_the_level_a_client_joins_at)
{
    LevelUpWatch watch;
    watch.observe(5, 0.0);
    CHECK(!watch.waiting());
    CHECK(!watch.due(true, 100.0));
    watch.observe(5, 1.0);
    CHECK(!watch.waiting());
}

TEST(level_up_watch_plays_one_level_up_once)
{
    LevelUpWatch watch;
    watch.observe(2, 0.0);
    watch.observe(3, 10.0);
    CHECK(watch.waiting() == 3);
    watch.observe(3, 11.0);
    CHECK(!watch.due(false, 11.0));
    CHECK(watch.due(false, 10.0 + k_level_up_max_wait) == 3);
    CHECK(!watch.waiting());
    CHECK(!watch.due(true, 100.0));
    watch.observe(3, 101.0);
    CHECK(!watch.waiting());
}

TEST(level_up_watch_waits_for_the_award_map_to_settle)
{
    LevelUpWatch watch;
    watch.observe(2, 0.0);
    watch.observe(3, 10.0);
    CHECK(!watch.due(true, 10.5));
    CHECK(!watch.due(true, 10.5 + k_level_up_settle / 2));
    CHECK(watch.due(true, 10.5 + k_level_up_settle) == 3);
}

TEST(level_up_watch_ignores_jumps_and_levels_seen_before)
{
    LevelUpWatch watch;
    watch.observe(2, 0.0);
    watch.observe(6, 1.0);
    CHECK(!watch.waiting());
    watch.observe(5, 2.0);
    watch.observe(6, 3.0);
    CHECK(!watch.waiting());
    watch.observe(7, 4.0);
    CHECK(watch.waiting() == 7);
}

TEST(level_up_watch_reset_starts_over)
{
    LevelUpWatch watch;
    watch.observe(2, 0.0);
    watch.observe(3, 1.0);
    watch.reset();
    CHECK(!watch.waiting());
    watch.observe(4, 2.0);
    CHECK(!watch.waiting());
    watch.observe(5, 3.0);
    watch.drop();
    CHECK(!watch.due(true, 100.0));
}

TEST(customer_hit_takes_one_positive_damage)
{
    const auto back = decode_hit(encode_hit(25.f));
    CHECK(back && *back == 25.f);
    CHECK(!decode_hit(encode_hit(0.f)));
    CHECK(!decode_hit(encode_hit(-1.f)));
    CHECK(!decode_hit(encode_hit(k_max_hit_damage * 2.f)));
    auto bytes = encode_hit(1.f);
    bytes.push_back(0);
    CHECK(!decode_hit(bytes));
}
