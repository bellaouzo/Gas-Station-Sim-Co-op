#include "Check.h"
#include "core/Every.h"

using gsscoop::core::Every;

TEST(every_first_run_is_at_once_and_the_second_within_two_intervals)
{
    Every e(1.0);
    CHECK(e.due(100.0));
    CHECK(!e.due(100.9));
    CHECK(e.due(102.0));
}

TEST(every_keeps_its_rate_when_frames_do_not_divide_the_interval)
{
    Every e(0.05);
    double now = 10.0;
    CHECK(e.due(now));
    while (!e.due(now))
    {
        now += 1.0 / 60.0;
    }
    const double start = now;
    int runs = 0;
    for (int frame = 0; frame < 600; ++frame)
    {
        now += 1.0 / 60.0;
        runs += e.due(now) ? 1 : 0;
    }
    CHECK(now - start > 9.9);
    CHECK(runs >= 198 && runs <= 201);
}

TEST(every_starts_over_after_a_long_gap)
{
    Every e(1.0);
    CHECK(e.due(100.0));
    CHECK(e.due(110.0));
    CHECK(!e.due(110.9));
    CHECK(e.due(111.0));
}

TEST(every_wait_before_it_is_due_puts_it_off_a_full_interval)
{
    Every e(1.0);
    CHECK(e.due(100.0));
    CHECK(e.due(110.0));
    e.wait(110.5);
    CHECK(e.waiting(111.4));
    CHECK(!e.waiting(111.5));
}

TEST(every_timers_started_together_drift_apart)
{
    Every a(0.5);
    Every b(0.5);
    CHECK(a.due(50.0));
    CHECK(b.due(50.0));
    double first_a = 0.0;
    double first_b = 0.0;
    for (double now = 50.0; now < 52.0; now += 0.001)
    {
        if (first_a == 0.0 && a.due(now))
        {
            first_a = now;
        }
        if (first_b == 0.0 && b.due(now))
        {
            first_b = now;
        }
    }
    CHECK(first_a > 50.0 && first_b > 50.0);
    CHECK(first_a != first_b);
}

TEST(every_reset_makes_it_due)
{
    Every e(5.0);
    CHECK(e.due(10.0));
    e.reset();
    CHECK(e.due(10.1));
}
