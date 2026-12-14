#include "Check.h"
#include "core/ScreenLayout.h"

#include <vector>

using namespace gsscoop::core;

namespace
{

bool overlaps_any(const Rect& r, const std::vector<Rect>& rects)
{
    for (const Rect& k : rects)
    {
        if (r.overlaps(k))
        {
            return true;
        }
    }
    return false;
}

} // namespace

TEST(screen_layout_clear_rect_stays_put)
{
    const std::vector<Rect> keep_out{{0, 0, 100, 100}};
    const Rect r{200, 200, 50, 20};
    const Rect out = clear_of(r, keep_out, {0, 0, 1000, 1000}, Slide::Vertical);
    CHECK_EQ(out.x, 200.f);
    CHECK_EQ(out.y, 200.f);
}

TEST(screen_layout_slides_the_short_way_along_the_axis)
{
    const std::vector<Rect> keep_out{{0, 0, 100, 100}};
    // nearer the bottom edge of the block than its top, and the top would leave the bounds anyway
    const Rect down = clear_of({10, 80, 50, 20}, keep_out, {0, 0, 1000, 1000}, Slide::Vertical);
    CHECK_EQ(down.x, 10.f);
    CHECK(down.y >= 100.f && down.y <= 110.f);
    const Rect right = clear_of({60, 10, 50, 20}, keep_out, {0, 0, 1000, 1000}, Slide::Horizontal);
    CHECK_EQ(right.y, 10.f);
    CHECK(right.x >= 100.f && right.x <= 110.f);
}

TEST(screen_layout_falls_back_to_the_other_axis)
{
    // a column the full height of the bounds, so only sideways gets out
    const std::vector<Rect> keep_out{{0, 0, 100, 500}};
    const Rect out = clear_of({20, 200, 40, 20}, keep_out, {0, 0, 800, 500}, Slide::Vertical);
    CHECK_EQ(out.y, 200.f);
    CHECK(out.x >= 100.f);
}

TEST(screen_layout_skips_a_gap_too_small_and_keeps_inside_bounds)
{
    const std::vector<Rect> keep_out{{0, 0, 100, 100}, {0, 105, 100, 100}};
    const Rect out = clear_of({10, 90, 50, 20}, keep_out, {0, 0, 1000, 400}, Slide::Vertical);
    CHECK(!overlaps_any(out, keep_out));
    CHECK(out.y >= 205.f && out.bottom() <= 400.f);
}

TEST(screen_layout_gives_up_unchanged_when_nothing_fits)
{
    const std::vector<Rect> keep_out{{0, 0, 300, 300}};
    const Rect r{10, 10, 50, 20};
    const Rect out = clear_of(r, keep_out, {0, 0, 300, 300}, Slide::Horizontal);
    CHECK_EQ(out.x, 10.f);
    CHECK_EQ(out.y, 10.f);
}

TEST(screen_layout_game_hud_covers_the_corners_and_sides)
{
    for (const Point screen : {Point{1920, 1080}, Point{1707, 960}, Point{2560, 1080}})
    {
        const auto hud = game_hud_rects(screen);
        const auto covered = [&](Point p) { return overlaps_any({p.x, p.y, 1, 1}, hud); };
        CHECK(covered({100, 50}));                         // money
        CHECK(covered({300, 50}));                         // popularity level
        CHECK(covered({100, 200}));                        // traffic meter
        CHECK(covered({screen.x - 100, 60}));              // clock
        CHECK(covered({screen.x - 150, screen.y / 2}));    // tasks
        CHECK(covered({100, screen.y / 2}));               // side notifications
        CHECK(!covered({screen.x / 2, screen.y / 2}));     // the middle is free
        CHECK(!covered({screen.x / 2, 30}));               // and the top centre, for the status bar
        CHECK(!covered({screen.x - 100, screen.y - 100})); // and the bottom right
    }
}

TEST(screen_layout_left_edge_chip_near_the_top_moves_below_the_hud)
{
    // the chip and chevron where an edge chip lands for a player just off the top left of a 720p window
    const Point screen{1707, 960};
    const auto hud = game_hud_rects(screen);
    const Rect safe{48, 96, screen.x - 96, screen.y - 168};
    const Rect out = clear_of({48, 120, 150, 26}, hud, safe, Slide::Vertical);
    CHECK_EQ(out.x, 48.f);
    CHECK(!overlaps_any(out, hud));
    CHECK(out.y > 120.f);
}
