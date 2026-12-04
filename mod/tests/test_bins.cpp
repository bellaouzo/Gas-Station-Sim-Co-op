#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/BinSync.h"

#include <limits>
#include <map>
#include <variant>

using namespace gsscoop::core;

TEST(bins_host_sends_each_change_once)
{
    BinSync s;
    std::map<NetId, BinLevel> levels{{1, {0.f, false}}, {2, {50.f, false}}};
    CHECK_EQ(s.changed(levels).size(), std::size_t{2});
    CHECK(s.changed(levels).empty());
    levels[2] = {150.f, true};
    const auto c = s.changed(levels);
    CHECK_EQ(c.size(), std::size_t{1});
    CHECK_EQ(c.front().first, NetId{2});
    CHECK(c.front().second.full);
    // A tiny float wobble is no change.
    levels[2].capacity += 0.001f;
    CHECK(s.changed(levels).empty());
    s.resend(1);
    CHECK_EQ(s.changed(levels).size(), std::size_t{1});
}

TEST(bins_client_puts_a_drifted_bin_back_after_the_grace)
{
    BinSync s;
    CHECK(!s.drift(1, {10.f, false}, 0.0, 2.0).has_value()); // no host level yet
    s.on_host(1, {25.f, false}, 0.0);
    CHECK(!s.drift(1, {25.f, false}, 1.0, 2.0).has_value());
    CHECK(!s.drift(1, {0.f, false}, 5.0, 2.0).has_value()); // first seen different
    CHECK(!s.drift(1, {0.f, false}, 6.5, 2.0).has_value());
    const auto fix = s.drift(1, {0.f, false}, 7.0, 2.0);
    CHECK(fix.has_value() && fix->capacity == 25.f);
    // The wait starts again after a fix.
    CHECK(!s.drift(1, {0.f, false}, 8.0, 2.0).has_value());
}

TEST(bins_a_report_holds_off_the_fix)
{
    BinSync s;
    s.on_host(1, {0.f, false}, 0.0);
    CHECK(!s.drift(1, {25.f, false}, 10.0, 2.0).has_value());
    s.reported(1, 11.0);
    CHECK(!s.drift(1, {25.f, false}, 12.5, 2.0).has_value());
    // The host answered with the new level, so nothing is left to fix.
    s.on_host(1, {25.f, false}, 12.6);
    CHECK(!s.drift(1, {25.f, false}, 20.0, 2.0).has_value());
    CHECK(s.host_level(1).has_value());
    CHECK(!s.host_level(2).has_value());
}

TEST(bins_messages_reject_bad_values)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(!(BinStateMsg{0, 1.f, false}.valid()));
    CHECK(!(BinStateMsg{1, -1.f, false}.valid()));
    CHECK(!(BinStateMsg{1, nan, false}.valid()));
    CHECK(!(BinStateMsg{1, 1e9f, false}.valid()));
    CHECK((BinStateMsg{1, 0.f, false}.valid()));
    CHECK(!(BinFillMsg{1, 0.f, false}.valid()));
    CHECK(!(BinFillMsg{1, nan, false}.valid()));
    CHECK(!(BinFillMsg{0, 25.f, false}.valid()));
    CHECK((BinFillMsg{1, 25.f, false}.valid()));
}

TEST(bins_messages_go_the_right_way)
{
    CHECK(direction_of<BinStateMsg>() == Direction::ToClient);
    CHECK(direction_of<BinFillMsg>() == Direction::ToHost);
}

TEST(bins_state_round_trips)
{
    const BinStateMsg in{7, 87.5f, true};
    const auto out = decode(encode(Message{in}));
    const auto* msg = out ? std::get_if<BinStateMsg>(&*out) : nullptr;
    CHECK(msg != nullptr);
    if (msg)
    {
        CHECK_EQ(msg->bin, NetId{7});
        CHECK_EQ(msg->capacity, 87.5f);
        CHECK(msg->full);
    }
}
