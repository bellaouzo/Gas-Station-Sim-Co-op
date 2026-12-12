#include "Check.h"
#include "core/sync/GarbageOrder.h"

#include <cstdint>
#include <vector>

using namespace gsscoop::core;

TEST(garbage_order_refused_while_a_truck_comes)
{
    CHECK(check_garbage_order(false, false) == GarbageCheck::Ok);
    CHECK(check_garbage_order(true, false) == GarbageCheck::Queued);
    CHECK(check_garbage_order(false, true) == GarbageCheck::OnRoad);
    CHECK(check_garbage_order(true, true) == GarbageCheck::Queued);
}

TEST(garbage_order_refusal_round_trip)
{
    for (const GarbageCheck c : {GarbageCheck::Queued, GarbageCheck::OnRoad, GarbageCheck::Failed})
    {
        CHECK(decode_garbage_refusal(encode_garbage_refusal(c)) == c);
    }
    CHECK(decode_garbage_refusal({}) == GarbageCheck::Ok);
    const std::vector<std::uint8_t> bad{9};
    CHECK(decode_garbage_refusal(bad) == GarbageCheck::Ok);
    const std::vector<std::uint8_t> long_data{1, 1};
    CHECK(decode_garbage_refusal(long_data) == GarbageCheck::Ok);
}

TEST(garbage_ask_one_at_a_time)
{
    GarbageAsk ask;
    CHECK(!ask.waiting(0.0));
    CHECK(ask.ask(1.0));
    CHECK(ask.waiting(2.0));
    CHECK(!ask.ask(2.0));
    ask.done();
    CHECK(ask.ask(3.0));
    CHECK(!ask.waiting(3.0 + GarbageAsk::k_timeout));
    CHECK(ask.ask(3.0 + GarbageAsk::k_timeout));
}
