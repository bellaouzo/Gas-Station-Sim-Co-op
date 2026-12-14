#include "Check.h"
#include "core/TextSizeCache.h"

using namespace gsscoop::core;

TEST(text_size_cache_keeps_sizes_between_refreshes)
{
    TextSizeCache c;
    CHECK(c.begin_frame(0.75f, 1280, 720, 0.0));
    CHECK(!c.find("Hosting", 18.f));
    CHECK(!c.store("Hosting", 18.f, {60, 20}));
    CHECK(!c.begin_frame(0.75f, 1280, 720, 0.1));
    const auto hit = c.find("Hosting", 18.f);
    CHECK(hit && hit->w == 60.f);
    CHECK(!c.find("Hosting", 16.f));
}

TEST(text_size_cache_drops_everything_when_the_window_changes)
{
    TextSizeCache c;
    c.begin_frame(0.75f, 1280, 720, 0.0);
    c.store("Steam", 14.f, {40, 16});
    // the scale is clamped at 0.75 below 810 px, so a resize there changes only the window size
    CHECK(c.begin_frame(0.75f, 1024, 576, 0.1));
    CHECK(!c.find("Steam", 14.f));
    c.store("Steam", 14.f, {40, 16});
    CHECK(c.begin_frame(1.f, 1920, 1080, 0.2));
    CHECK(!c.find("Steam", 14.f));
}

TEST(text_size_cache_refreshes_often_at_first_then_less)
{
    TextSizeCache c;
    c.begin_frame(0.75f, 1280, 720, 0.0);
    double now = 0.0;
    int refreshes = 0;
    double last = 0.0, gap = 0.0;
    while (now < 200.0)
    {
        now += 1.0 / 60.0;
        if (c.begin_frame(0.75f, 1280, 720, now))
        {
            gap = now - last;
            last = now;
            ++refreshes;
            if (refreshes == 1)
            {
                CHECK(now < TextSizeCache::k_first_refresh + 0.05);
            }
        }
    }
    CHECK(refreshes >= 8 && refreshes <= 14);
    CHECK(gap <= TextSizeCache::k_max_refresh + 0.05 && gap >= TextSizeCache::k_max_refresh - 0.05);
}

TEST(text_size_cache_starts_the_quick_refreshes_again_after_a_resize)
{
    TextSizeCache c;
    c.begin_frame(0.75f, 1280, 720, 0.0);
    for (double now = 0.0; now < 120.0; now += 0.1)
    {
        c.begin_frame(0.75f, 1280, 720, now);
    }
    CHECK(c.begin_frame(1.f, 1920, 1080, 120.0));
    CHECK(!c.begin_frame(1.f, 1920, 1080, 120.0 + TextSizeCache::k_first_refresh - 0.1));
    CHECK(c.begin_frame(1.f, 1920, 1080, 120.0 + TextSizeCache::k_first_refresh + 0.01));
}

TEST(text_size_cache_never_keeps_an_empty_size)
{
    TextSizeCache c;
    c.begin_frame(0.75f, 1280, 720, 0.0);
    c.store("Hosting", 18.f, {0, 0});
    CHECK(!c.find("Hosting", 18.f));
    c.store("", 18.f, {0, 20});
    CHECK(c.find("", 18.f).has_value());
}

TEST(text_size_cache_reports_a_size_that_changed_across_a_refresh)
{
    TextSizeCache c;
    c.begin_frame(0.75f, 1280, 720, 0.0);
    c.store("Hosting", 18.f, {12, 20});
    c.store("Steam", 14.f, {40, 16});
    CHECK(c.begin_frame(0.75f, 1280, 720, 1.0));
    const auto before = c.store("Hosting", 18.f, {61, 20});
    CHECK(before && before->w == 12.f);
    CHECK(!c.store("Steam", 14.f, {40.2f, 16}));
    // not after a resize, when every size is expected to change
    CHECK(c.begin_frame(1.f, 1920, 1080, 1.1));
    CHECK(!c.store("Hosting", 18.f, {80, 26}));
}
