#include "Check.h"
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
