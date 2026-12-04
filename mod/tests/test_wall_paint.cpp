#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/WallPaintSync.h"

#include <limits>
#include <set>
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

TEST(wall_paint_repaint_is_a_new_look_or_more_durability)
{
    CHECK(repainted(paint(0.1f, 50.f), paint(0.6f, 50.f)));
    CHECK(repainted(paint(0.1f, 50.f), paint(0.1f, 100.f)));
    CHECK(repainted(paint(0.1f, 50.f), paint(0.1f, 50.f, k_wallpaper_type)));
    CHECK(!repainted(paint(0.1f, 50.f), paint(0.1f, 40.f)));
    CHECK(!repainted(paint(0.1f, 50.f), paint(0.1001f, 50.f)));
}

TEST(wall_paint_wear_is_never_worth_applying)
{
    CHECK(!worth_applying(paint(0.1f, 64.4f), paint(0.1f, 64.3f)));
    CHECK(!worth_applying(paint(0.1f, 64.3f), paint(0.1f, 64.4f)));
    CHECK(worth_applying(paint(0.1f, 100.f), paint(0.6f, 100.f)));
    // A fresh coat of the same colour over worn paint.
    CHECK(worth_applying(paint(0.1f, 40.f), paint(0.1f, 100.f)));
    CHECK(!worth_applying(paint(0.1f, 100.f), paint(0.1f, 40.f)));
}

TEST(wall_paint_is_sent_once_when_settled)
{
    WallPaintSync s;
    const WallSideKey k{30, 0};
    WallSides local{{k, paint(0.7f, 92.f)}};
    CHECK(s.finished(local, 0.0, {}).empty()); // the first look is only remembered
    local[k].current = 91.f;
    CHECK(s.finished(local, 0.5, {}).empty()); // wear
    CHECK(!s.pending(k));
    // Painting: a new colour, then durability rising every poll.
    local[k] = paint(0.1f, 1.f);
    CHECK(s.finished(local, 1.0, {}).empty());
    CHECK(s.pending(k));
    for (int i = 1; i <= 10; ++i)
    {
        local[k].current = 1.f + 8.f * static_cast<float>(i);
        CHECK(s.finished(local, 1.0 + 0.5 * i, {}).empty());
    }
    CHECK_EQ(s.finished(local, 7.6, {}).size(), std::size_t{1}); // stable past the settle time
    CHECK(!s.pending(k));
    CHECK(s.finished(local, 9.0, {}).empty());
}

TEST(wall_paint_open_minigame_waits_for_full_durability)
{
    WallPaintSync s;
    const WallSideKey k{30, 1};
    WallSides local{{k, paint(0.7f, 92.f)}};
    s.finished(local, 0.0, {});
    local[k] = paint(0.1f, 40.f);
    const std::set<NetId> painting{30};
    CHECK(s.finished(local, 1.0, painting).empty());
    CHECK(s.finished(local, 10.0, painting).empty()); // paused, but the minigame is open
    local[k].current = 100.f;
    const auto done = s.finished(local, 10.5, painting);
    CHECK_EQ(done.size(), std::size_t{1});
    CHECK(done.front().second.current == 100.f);
}

TEST(wall_paint_applied_paint_is_not_sent_back)
{
    WallPaintSync s;
    const WallSideKey k{5, 1};
    WallSides local{{k, paint(0.1f, 80.f)}};
    s.finished(local, 0.0, {});
    local[k] = paint(0.7f, 100.f);
    s.seen(k, local[k]);
    CHECK(s.finished(local, 1.0, {}).empty());
    CHECK(s.finished(local, 5.0, {}).empty());
    CHECK(!s.pending(k));
}

TEST(wall_paint_client_puts_a_different_look_back_after_the_grace)
{
    WallPaintSync s;
    const WallSideKey k{3, 0};
    CHECK(!s.drift(k, paint(0.1f, 50.f), 0.0, 3.0, false).has_value()); // nothing from the host yet
    s.on_host(k, paint(0.4f, 90.f), 0.0);
    CHECK(!s.drift(k, paint(0.4f, 20.f), 10.0, 3.0, false).has_value()); // wear alone never
    CHECK(!s.drift(k, paint(0.1f, 50.f), 11.0, 3.0, false).has_value());
    CHECK(!s.drift(k, paint(0.1f, 50.f), 13.0, 3.0, false).has_value());
    const auto fix = s.drift(k, paint(0.1f, 50.f), 14.0, 3.0, false);
    CHECK(fix.has_value() && fix->r == 0.4f);
    CHECK(!s.drift(k, paint(0.1f, 50.f), 15.0, 3.0, false).has_value());
    // Never while it is painted here.
    CHECK(!s.drift(k, paint(0.1f, 50.f), 30.0, 3.0, true).has_value());
    CHECK(!s.drift(k, paint(0.1f, 50.f), 40.0, 3.0, true).has_value());
    CHECK(s.host_paint(k).has_value());
    CHECK(!s.host_paint({3, 1}).has_value());
}

TEST(wall_paint_own_repaint_is_not_put_back)
{
    WallPaintSync s;
    const WallSideKey k{3, 0};
    WallSides local{{k, paint(0.1f, 100.f)}};
    s.finished(local, 0.0, {});
    s.on_host(k, paint(0.1f, 100.f), 0.0);
    local[k] = paint(0.9f, 10.f);
    s.finished(local, 1.0, {});
    CHECK(!s.drift(k, local[k], 20.0, 3.0, false).has_value()); // still pending
    local[k].current = 100.f;
    const auto done = s.finished(local, 21.0, {});
    CHECK_EQ(done.size(), std::size_t{1});
    s.on_host(k, done.front().second, 21.0); // what the client does after reporting
    CHECK(!s.drift(k, local[k], 40.0, 3.0, false).has_value());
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
