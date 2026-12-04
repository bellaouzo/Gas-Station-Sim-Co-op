#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/WallPaintSync.h"

#include <limits>
#include <string>

using namespace gsscoop::core;

namespace
{

WallPaint paint(float r, float current, std::uint8_t type = 0)
{
    return WallPaint{current, 100.f, r, 0.5f, 0.5f, 1.f, type, type == k_wallpaper_type ? "/Game/W.W" : ""};
}

bool decodes(const Message& m)
{
    return decode(encode(m)).has_value();
}

} // namespace

TEST(wall_paint_host_sends_each_change_once)
{
    WallPaintSync s;
    WallSides sides{{{1, 0}, paint(0.1f, 100.f)}, {{1, 1}, paint(0.2f, 100.f)}, {{2, 0}, paint(0.3f, 50.f)}};
    CHECK_EQ(s.changed(sides).size(), std::size_t{3});
    CHECK(s.changed(sides).empty());
    sides[{1, 1}] = paint(0.9f, 100.f);
    const auto c = s.changed(sides);
    CHECK_EQ(c.size(), std::size_t{1});
    CHECK(c.front().first == (WallSideKey{1, 1}));
    // A little wear is no change until it adds up.
    sides[{2, 0}].current -= 0.2f;
    CHECK(s.changed(sides).empty());
    sides[{2, 0}].current -= 0.4f;
    CHECK_EQ(s.changed(sides).size(), std::size_t{1});
    s.resend({1, 0});
    CHECK_EQ(s.changed(sides).size(), std::size_t{1});
}

TEST(wall_paint_repaint_is_a_new_look_or_more_durability)
{
    CHECK(repainted(paint(0.1f, 50.f), paint(0.6f, 50.f)));
    CHECK(repainted(paint(0.1f, 50.f), paint(0.1f, 100.f)));
    CHECK(repainted(paint(0.1f, 50.f), paint(0.1f, 50.f, k_wallpaper_type)));
    CHECK(!repainted(paint(0.1f, 50.f), paint(0.1f, 40.f)));
    CHECK(!repainted(paint(0.1f, 50.f), paint(0.1001f, 50.f)));
}

TEST(wall_paint_client_reports_repaints_not_wear)
{
    WallPaintSync s;
    WallSides local{{{5, 0}, paint(0.1f, 80.f)}};
    CHECK(s.painted(local, 0.0).empty()); // the first look is only remembered
    local[{5, 0}].current = 70.f;
    CHECK(s.painted(local, 1.0).empty());
    local[{5, 0}] = paint(0.8f, 100.f);
    const auto p = s.painted(local, 2.0);
    CHECK_EQ(p.size(), std::size_t{1});
    CHECK(p.front().second.r == 0.8f);
    CHECK(s.painted(local, 3.0).empty());
    CHECK(!s.settled({5, 0}, 4.0, 3.0));
    CHECK(s.settled({5, 0}, 5.0, 3.0));
    CHECK(s.settled({6, 0}, 0.0, 3.0));
}

TEST(wall_paint_applied_host_paint_is_not_reported_back)
{
    WallPaintSync s;
    WallSides local{{{5, 1}, paint(0.1f, 80.f)}};
    CHECK(s.painted(local, 0.0).empty());
    s.on_host({5, 1}, paint(0.7f, 100.f), 1.0);
    local[{5, 1}] = paint(0.7f, 100.f);
    s.seen({5, 1}, local[{5, 1}]);
    CHECK(s.painted(local, 1.5).empty());
    CHECK(!s.drift({5, 1}, local[{5, 1}], 10.0, 3.0).has_value());
}

TEST(wall_paint_client_puts_a_drifted_side_back_after_the_grace)
{
    WallPaintSync s;
    const WallSideKey k{3, 0};
    CHECK(!s.drift(k, paint(0.1f, 50.f), 0.0, 3.0).has_value()); // nothing from the host yet
    s.on_host(k, paint(0.4f, 90.f), 0.0);
    CHECK(!s.drift(k, paint(0.4f, 90.f), 1.0, 3.0).has_value());
    CHECK(!s.drift(k, paint(0.1f, 50.f), 5.0, 3.0).has_value()); // first seen different
    CHECK(!s.drift(k, paint(0.1f, 50.f), 7.0, 3.0).has_value());
    const auto fix = s.drift(k, paint(0.1f, 50.f), 8.0, 3.0);
    CHECK(fix.has_value() && fix->r == 0.4f);
    CHECK(!s.drift(k, paint(0.1f, 50.f), 9.0, 3.0).has_value());
    CHECK(s.host_paint(k).has_value());
    CHECK(!s.host_paint({3, 1}).has_value());
}

TEST(wall_paint_own_repaint_holds_off_the_fix)
{
    WallPaintSync s;
    const WallSideKey k{3, 0};
    WallSides local{{k, paint(0.1f, 50.f)}};
    s.painted(local, 0.0);
    s.on_host(k, paint(0.1f, 50.f), 0.0);
    local[k] = paint(0.9f, 60.f);
    CHECK_EQ(s.painted(local, 10.0).size(), std::size_t{1});
    // The host's older paint must not undo the painting while it goes on.
    CHECK(!s.drift(k, local[k], 11.0, 3.0).has_value());
    CHECK(!s.drift(k, local[k], 12.9, 3.0).has_value());
    s.on_host(k, local[k], 11.5);
    CHECK(!s.drift(k, local[k], 30.0, 3.0).has_value());
}

TEST(wall_paint_messages_reject_bad_values)
{
    const WallPaint good = paint(0.5f, 50.f);
    CHECK(decodes(WallPaintMsg{7, 1, good}));
    CHECK(!decodes(WallPaintMsg{k_no_entity, 0, good}));
    CHECK(!decodes(WallPaintMsg{7, 2, good}));
    WallPaint bad = good;
    bad.type = 3;
    CHECK(!decodes(WallPaintedMsg{7, 0, bad}));
    bad = good;
    bad.current = std::numeric_limits<float>::quiet_NaN();
    CHECK(!decodes(WallPaintedMsg{7, 0, bad}));
    bad = good;
    bad.max = -1.f;
    CHECK(!decodes(WallPaintMsg{7, 0, bad}));
    bad = good;
    bad.g = std::numeric_limits<float>::infinity();
    CHECK(!decodes(WallPaintMsg{7, 0, bad}));
}

TEST(wall_paint_messages_go_the_right_way)
{
    CHECK(direction_of(Message{WallPaintMsg{}}) == Direction::ToClient);
    CHECK(direction_of(Message{WallPaintedMsg{}}) == Direction::ToHost);
}
