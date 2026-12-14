#include "Check.h"
#include "core/sync/PaintingOrder.h"

#include <cstdint>
#include <vector>

using namespace gsscoop::core;

TEST(repaint_cost_follows_the_station_level)
{
    CHECK(repaint_cost(0) == 500.f);
    CHECK(repaint_cost(1) == 500.f);
    CHECK(repaint_cost(5) == 500.f);
    CHECK(repaint_cost(6) == 500.f);
    CHECK(repaint_cost(7) == 600.f);
    CHECK(repaint_cost(12) == 1100.f);
}

TEST(painting_order_refused_while_the_painters_come)
{
    CHECK(check_painting_order(false, false, 600.f, 500.f, false) == PaintingCheck::Ok);
    CHECK(check_painting_order(true, false, 600.f, 500.f, false) == PaintingCheck::Queued);
    CHECK(check_painting_order(false, true, 600.f, 500.f, false) == PaintingCheck::OnRoad);
    CHECK(check_painting_order(true, true, 600.f, 500.f, true) == PaintingCheck::Queued);
}

TEST(painting_order_needs_the_money_unless_paid)
{
    CHECK(check_painting_order(false, false, 500.f, 500.f, false) == PaintingCheck::Ok);
    CHECK(check_painting_order(false, false, 499.f, 500.f, false) == PaintingCheck::NoMoney);
    CHECK(check_painting_order(false, false, 0.f, 500.f, true) == PaintingCheck::Ok);
}

TEST(painting_order_args_round_trip)
{
    CHECK(decode_painting_args(encode_painting_args(true)) == std::optional<bool>(true));
    CHECK(decode_painting_args(encode_painting_args(false)) == std::optional<bool>(false));
    CHECK(!decode_painting_args({}).has_value());
    const std::vector<std::uint8_t> bad{2};
    CHECK(!decode_painting_args(bad).has_value());
    const std::vector<std::uint8_t> long_args{1, 0};
    CHECK(!decode_painting_args(long_args).has_value());
}

TEST(painting_order_refusal_round_trip)
{
    for (const PaintingCheck c :
         {PaintingCheck::Queued, PaintingCheck::OnRoad, PaintingCheck::NoMoney, PaintingCheck::Failed})
    {
        CHECK(decode_painting_refusal(encode_painting_refusal(c)) == c);
    }
    CHECK(decode_painting_refusal({}) == PaintingCheck::Ok);
    const std::vector<std::uint8_t> bad{9};
    CHECK(decode_painting_refusal(bad) == PaintingCheck::Ok);
}
