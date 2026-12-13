#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/StatCreditBook.h"

#include <cmath>
#include <limits>
#include <vector>

using namespace gsscoop::core;

namespace
{

constexpr std::uint8_t k_shop_served = 0;
constexpr std::uint8_t k_fuel_served = 1;
constexpr std::uint8_t k_cars_repaired = 8;
constexpr std::uint8_t k_money_earned = 10;
constexpr std::uint8_t k_happy_earned = 11;
constexpr std::uint8_t k_popularity = 12;
constexpr std::uint8_t k_cars_washed = 13;
constexpr PlayerId k_client = 2;

StatValues counts(float shop, float fuel, float money, float washed)
{
    StatValues v{};
    v[k_shop_served] = shop;
    v[k_fuel_served] = fuel;
    v[k_money_earned] = money;
    v[k_cars_washed] = washed;
    return v;
}

} // namespace

TEST(stat_credit_names_and_station_stats)
{
    CHECK_EQ(stat_name(k_shop_served), std::string_view("SHOP_CUSTOMER_SERVED"));
    CHECK_EQ(stat_name(26), std::string_view("SHADY_TRASH_PICKUP"));
    CHECK_EQ(stat_name(27), std::string_view("unknown stat"));
    CHECK(station_stat(k_money_earned));
    CHECK(station_stat(k_happy_earned));
    CHECK(station_stat(k_popularity));
    CHECK(!station_stat(k_shop_served));
    CHECK(!station_stat(k_cars_washed));
}

TEST(stat_credit_held_value_undoes_what_add_value_adds)
{
    CHECK_EQ(held_value(k_shop_served, 1.f, 40.f), 39.f);
    CHECK_EQ(held_value(k_money_earned, 12.5f, 100.f), 87.5f);
    CHECK_EQ(held_value(k_money_earned, -5.f, 100.f), 100.f);
    CHECK_EQ(held_value(k_popularity, 3.f, 4.f), 4.f);
}

TEST(stat_credit_hooked_adds_are_credited)
{
    StatCreditBook book;
    CHECK(book.open(k_client, counts(40.f, 7.f, 500.f, 2.f)));
    CHECK(book.is_open());
    CHECK_EQ(book.player(), k_client);
    CHECK(book.on_add(k_shop_served, 1.f));
    CHECK(!book.on_add(k_money_earned, 12.f));
    // The hook held the count, so the host's game left it where it was.
    const auto closed = book.close(counts(40.f, 7.f, 512.f, 2.f));
    CHECK(!book.is_open());
    CHECK_EQ(closed.players.size(), std::size_t{1});
    CHECK_EQ(closed.players[0], k_client);
    CHECK(!closed.host_keeps);
    CHECK_EQ(closed.credits.size(), std::size_t{1});
    CHECK_EQ(closed.credits[0].stat, k_shop_served);
    CHECK_EQ(closed.credits[0].amount, 1.f);
    CHECK(closed.restore.empty());
}

TEST(stat_credit_counts_raised_without_the_hook_are_credited_and_put_back)
{
    StatCreditBook book;
    book.open(k_client, counts(40.f, 7.f, 500.f, 2.f));
    const auto closed = book.close(counts(40.f, 7.f, 520.f, 3.f));
    CHECK_EQ(closed.credits.size(), std::size_t{1});
    CHECK_EQ(closed.credits[0].stat, k_cars_washed);
    CHECK_EQ(closed.credits[0].amount, 1.f);
    CHECK_EQ(closed.restore.size(), std::size_t{1});
    CHECK_EQ(closed.restore[0].first, k_cars_washed);
    CHECK_EQ(closed.restore[0].second, 2.f);
}

TEST(stat_credit_a_held_add_the_game_skipped_is_put_back)
{
    StatCreditBook book;
    book.open(k_client, counts(40.f, 7.f, 500.f, 2.f));
    book.on_add(k_fuel_served, 1.f);
    const auto closed = book.close(counts(40.f, 6.f, 500.f, 2.f));
    CHECK_EQ(closed.credits.size(), std::size_t{1});
    CHECK_EQ(closed.credits[0].stat, k_fuel_served);
    CHECK_EQ(closed.credits[0].amount, 1.f);
    CHECK_EQ(closed.restore.size(), std::size_t{1});
    CHECK_EQ(closed.restore[0].second, 7.f);
}

TEST(stat_credit_only_one_open_at_a_time)
{
    StatCreditBook book;
    CHECK(!book.on_add(k_shop_served, 1.f));
    CHECK(book.open(k_client, counts(0.f, 0.f, 0.f, 0.f)));
    CHECK(!book.open(3, counts(0.f, 0.f, 0.f, 0.f)));
    CHECK_EQ(book.player(), k_client);
    book.close({});
    CHECK_EQ(book.player(), k_no_player);
    CHECK(book.close({}).credits.empty());
}

TEST(stat_credit_bad_adds_are_not_credited)
{
    StatCreditBook book;
    book.open(k_client, counts(1.f, 1.f, 1.f, 1.f));
    CHECK(!book.on_add(27, 1.f));
    CHECK(!book.on_add(k_shop_served, std::numeric_limits<float>::quiet_NaN()));
    book.on_add(k_shop_served, 1.f);
    book.on_add(k_shop_served, -1.f);
    const auto closed = book.close(counts(1.f, 1.f, 1.f, std::numeric_limits<float>::infinity()));
    CHECK(closed.credits.empty());
    CHECK(closed.restore.empty());
}

TEST(stat_credit_shared_work_is_credited_to_each_player)
{
    StatCreditBook book;
    CHECK(!book.open(std::vector<PlayerId>{}, false, counts(0.f, 0.f, 0.f, 0.f)));
    CHECK(!book.open(std::vector<PlayerId>{k_no_player}, false, counts(0.f, 0.f, 0.f, 0.f)));
    CHECK(book.open(std::vector<PlayerId>{k_client, 3}, false, counts(40.f, 7.f, 500.f, 2.f)));
    CHECK_EQ(book.player(), k_client);
    CHECK(book.on_add(k_cars_repaired, 1.f));
    const auto closed = book.close(counts(40.f, 7.f, 500.f, 2.f));
    CHECK_EQ(closed.players.size(), std::size_t{2});
    CHECK_EQ(closed.players[1], PlayerId{3});
    CHECK_EQ(closed.credits.size(), std::size_t{1});
    CHECK_EQ(closed.credits[0].stat, k_cars_repaired);
    CHECK_EQ(closed.credits[0].amount, 1.f);
    CHECK(closed.restore.empty());
}

TEST(stat_credit_the_host_keeps_its_count_when_it_shared_the_work)
{
    StatCreditBook book;
    StatValues before = counts(40.f, 7.f, 500.f, 2.f);
    before[k_cars_repaired] = 9.f;
    CHECK(book.open(std::vector<PlayerId>{k_client}, true, before));
    // Not held: the add goes through on the host, so the rise is the credit and nothing is put back.
    CHECK(!book.on_add(k_cars_repaired, 1.f));
    StatValues after = before;
    after[k_cars_repaired] = 10.f;
    const auto closed = book.close(after);
    CHECK(closed.host_keeps);
    CHECK_EQ(closed.credits.size(), std::size_t{1});
    CHECK_EQ(closed.credits[0].stat, k_cars_repaired);
    CHECK_EQ(closed.credits[0].amount, 1.f);
    CHECK(closed.restore.empty());
}

TEST(stat_credit_a_kept_add_the_game_skipped_is_not_credited)
{
    StatCreditBook book;
    StatValues before = counts(40.f, 7.f, 500.f, 2.f);
    before[k_cars_repaired] = 9.f;
    book.open(std::vector<PlayerId>{k_client}, true, before);
    book.on_add(k_cars_repaired, 1.f);
    CHECK(book.close(before).credits.empty());
}

TEST(stat_credit_message)
{
    CHECK((StatCreditMsg{k_shop_served, 1.f}).valid());
    CHECK(!(StatCreditMsg{27, 1.f}).valid());
    CHECK(!(StatCreditMsg{k_shop_served, 0.f}).valid());
    CHECK(!(StatCreditMsg{k_shop_served, 2e6f}).valid());
    CHECK(direction_of<StatCreditMsg>() == Direction::ToClient);
    const auto back = decode(encode(Message{StatCreditMsg{k_cars_washed, 1.f}}));
    CHECK(back.has_value());
    CHECK_EQ(std::get<StatCreditMsg>(*back).stat, k_cars_washed);
    CHECK_EQ(std::get<StatCreditMsg>(*back).amount, 1.f);
}
