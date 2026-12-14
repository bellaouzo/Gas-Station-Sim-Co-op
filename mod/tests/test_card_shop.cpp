#include "Check.h"
#include "core/sync/CardShopSync.h"

#include <optional>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_bear = "/CollectibleItems/Blueprints/CollectibleCard_BP_Child001.CollectibleCard_BP_Child001_C";
const std::string k_bomb = "/CollectibleItems/Blueprints/CollectibleCard_BP_Child003.CollectibleCard_BP_Child003_C";

} // namespace

TEST(card_basket_cost_cuts_each_step_like_the_game)
{
    const std::vector<float> prices{12.7f, 12.7f};
    // 0 + 12.7 -> 12, 12 + 12.7 -> 24
    CHECK_EQ(card_basket_cost(prices, 0, 0), 24);
    CHECK_EQ(card_basket_cost({}, 25, 150), 0);
}

TEST(card_basket_cost_adds_the_fee_under_the_threshold)
{
    const std::vector<float> prices{40.f, 50.f};
    CHECK_EQ(card_basket_cost(prices, 25, 150), 115);
    CHECK_EQ(card_basket_cost(prices, 25, 90), 90);
    CHECK_EQ(card_basket_cost(prices, 25, 91), 115);
    const std::vector<float> bad{1e30f};
    CHECK_EQ(card_basket_cost(bad, 0, 0), -1);
}

TEST(card_order_needs_more_money_than_it_costs)
{
    CHECK(card_order_affordable(100.5f, 100));
    CHECK(!card_order_affordable(100.f, 100));
    CHECK(!card_order_affordable(-5.f, 0));
}

TEST(card_order_args_round_trip)
{
    const CardOrder order{{k_bear, k_bomb}, 115};
    const auto back = decode_card_order(encode_card_order(order));
    CHECK(back.has_value());
    CHECK_EQ(back->cards.size(), std::size_t{2});
    CHECK(back->cards[1] == k_bomb);
    CHECK_EQ(back->cost, 115);
    CHECK(!decode_card_order({}).has_value());
    CHECK(!decode_card_order(encode_card_order(CardOrder{{}, 10})).has_value());
    CHECK(!decode_card_order(encode_card_order(CardOrder{{k_bear}, -1})).has_value());
    CHECK(!decode_card_order(encode_card_order(CardOrder{{""}, 10})).has_value());
    CardOrder big{std::vector<std::string>(k_max_card_order + 1, k_bear), 10};
    CHECK(!big.valid());
}

TEST(card_order_refusal_round_trip)
{
    CHECK(decode_card_order_refusal(encode_card_order_refusal(CardOrderRefusal::WrongPrice)) ==
          CardOrderRefusal::WrongPrice);
    CHECK(decode_card_order_refusal({}) == CardOrderRefusal::None);
    const std::vector<std::uint8_t> junk{200};
    CHECK(decode_card_order_refusal(junk) == CardOrderRefusal::None);
}

TEST(host_charges_the_buyers_total_when_it_fits_its_prices)
{
    const std::vector<std::optional<float>> prices{40.f, 50.f};
    auto check = check_card_order(CardOrder{{k_bear, k_bomb}, 115}, prices, 500.f);
    CHECK(check.refusal == CardOrderRefusal::None);
    CHECK_EQ(check.charge, 115);
    check = check_card_order(CardOrder{{k_bear, k_bomb}, 90}, prices, 500.f);
    CHECK(check.refusal == CardOrderRefusal::None);
    CHECK_EQ(check.charge, 90);
}

TEST(host_refuses_a_card_order_it_cant_price_or_pay)
{
    const std::vector<std::optional<float>> prices{40.f, 50.f};
    CHECK(check_card_order(CardOrder{{k_bear, k_bomb}, 80}, prices, 500.f).refusal == CardOrderRefusal::WrongPrice);
    CHECK(check_card_order(CardOrder{{k_bear, k_bomb}, 90 + k_max_card_fee + 1}, prices, 1e7f).refusal ==
          CardOrderRefusal::WrongPrice);
    CHECK(check_card_order(CardOrder{{k_bear, k_bomb}, 115}, prices, 115.f).refusal == CardOrderRefusal::NoMoney);
    const std::vector<std::optional<float>> unknown{40.f, std::nullopt};
    CHECK(check_card_order(CardOrder{{k_bear, k_bomb}, 90}, unknown, 500.f).refusal == CardOrderRefusal::NotACard);
    const std::vector<std::optional<float>> short_list{40.f};
    CHECK(check_card_order(CardOrder{{k_bear, k_bomb}, 90}, short_list, 500.f).refusal == CardOrderRefusal::NotACard);
}

TEST(card_order_wait_lets_one_order_out_at_a_time)
{
    CardOrderWait wait;
    CHECK(wait.start(10.0));
    CHECK(!wait.start(11.0));
    CHECK(wait.waiting(11.0));
    wait.done();
    CHECK(wait.start(12.0));
    // an answer that never comes frees it after the timeout
    CHECK(!wait.waiting(12.0 + CardOrderWait::k_timeout));
    CHECK(wait.start(12.0 + CardOrderWait::k_timeout));
}
