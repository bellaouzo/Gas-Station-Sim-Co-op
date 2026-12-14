#include "Check.h"
#include "core/session/FetchTimers.h"
#include "core/session/Session.h"
#include "LagFetch.h"

#include <cstdint>
#include <string>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

using GiveUp = FetchTimers::GiveUp;

// the host's notices every 5 s, as they land, from `from` up to `until`
void notices(FetchTimers& t, double from, double until)
{
    for (double at = from; at <= until; at += 5.0)
    {
        t.on_intro_wait(30, at);
        CHECK(t.tick(at, 0, 0) == GiveUp::No);
    }
}

} // namespace

TEST(fetch_timers_no_answer_after_the_connect_timeout_and_grace)
{
    FetchTimers t;
    t.start(100.0, k_enet_connect);
    const double limit = 100.0 + k_enet_connect + FetchTimers::k_answer_grace;
    CHECK(t.tick(limit, 0, 0) == GiveUp::No);
    CHECK(t.tick(limit + 0.01, 0, 0) == GiveUp::NoAnswer);
    CHECK(!t.waiting());
}

TEST(fetch_timers_new_bytes_restart_the_stall_clock)
{
    FetchTimers t;
    t.start(0.0, k_enet_connect);
    CHECK(t.tick(14.0, 1000, 50000) == GiveUp::No);
    CHECK(t.tick(30.0, 2000, 50000) == GiveUp::No);
    CHECK(t.tick(45.0, 2000, 50000) == GiveUp::No); // the same count again is no progress
    CHECK(t.tick(30.0 + FetchTimers::k_stall_timeout, 2000, 50000) == GiveUp::No);
    CHECK(t.tick(30.01 + FetchTimers::k_stall_timeout, 2000, 50000) == GiveUp::Stalled);
}

TEST(fetch_timers_intro_notices_keep_the_fetch_until_they_stop)
{
    FetchTimers t;
    t.start(0.0, k_enet_connect);
    t.on_intro_wait(45, 2.0);
    CHECK(t.waiting());
    CHECK_EQ(t.wait_seconds_left(2.0), 45);
    CHECK_EQ(t.wait_seconds_left(10.5), 37);
    CHECK_EQ(t.wait_seconds_left(100.0), 0);
    notices(t, 7.0, 60.0); // past the answer deadline and the stall timeout
    const double last = 57.0;
    CHECK(t.tick(last + FetchTimers::k_wait_timeout, 0, 0) == GiveUp::No);
    CHECK(t.tick(last + FetchTimers::k_wait_timeout + 0.01, 0, 0) == GiveUp::HostSilent);
}

TEST(fetch_timers_an_intro_longer_than_the_limit_is_given_up)
{
    FetchTimers t;
    t.start(0.0, k_enet_connect);
    notices(t, 1.0, 1.0 + FetchTimers::k_max_host_wait);
    CHECK(t.tick(1.0 + FetchTimers::k_max_host_wait, 0, 0) == GiveUp::No);
    CHECK(t.tick(1.01 + FetchTimers::k_max_host_wait, 0, 0) == GiveUp::IntroTooLong);
}

TEST(fetch_timers_the_intro_limit_ends_when_the_save_starts)
{
    FetchTimers t;
    t.start(0.0, k_enet_connect);
    notices(t, 1.0, 231.0);
    std::uint32_t got = 0;
    for (double at = 232.0; at < 300.0; at += 1.0)
    {
        got += 1000;
        CHECK(t.tick(at, got, 1000000) == GiveUp::No);
    }
    CHECK(t.tick(299.0 + FetchTimers::k_stall_timeout + 0.01, got, 1000000) == GiveUp::Stalled);
}

TEST(fetch_timers_start_forgets_the_last_fetch)
{
    FetchTimers t;
    t.start(0.0, k_enet_connect);
    t.on_intro_wait(30, 1.0);
    CHECK(t.tick(5.0, 3000, 9000) == GiveUp::No);
    t.start(400.0, k_enet_connect);
    CHECK(!t.waiting());
    CHECK(t.tick(400.0 + k_enet_connect + FetchTimers::k_answer_grace + 0.01, 0, 0) == GiveUp::NoAnswer);
}

TEST(fetch_timers_give_up_texts)
{
    CHECK_EQ(std::string(give_up_text(GiveUp::NoAnswer)), std::string("no answer from the host"));
    CHECK_EQ(std::string(give_up_text(GiveUp::Stalled)), std::string("the download stalled"));
    CHECK_EQ(std::string(give_up_text(GiveUp::HostSilent)), std::string("the host stopped answering during its intro"));
    CHECK_EQ(std::string(give_up_text(GiveUp::IntroTooLong)), std::string("the host's intro never ended"));
    CHECK(give_up_text(GiveUp::No).empty());
}

TEST(fetch_timers_lag_a_transfer_never_gives_up)
{
    for (const Link& link : {k_50ms, k_150ms, k_400ms, k_1s})
    {
        LagFetch f(link);
        f.serve(save_of(k_big_save, link.seed));
        CHECK(f.run_until([&] { return f.received().has_value(); }, 120.0));
        CHECK(!f.gave_up.has_value());
        CHECK(!f.dropped_at.has_value());
    }
}

TEST(fetch_timers_lag_a_long_intro_wait_then_the_transfer)
{
    for (const Link& link : {k_400ms, k_1s})
    {
        LagFetch f(link);
        for (int left = 90; left >= 0; left -= 5)
        {
            f.hold(static_cast<std::uint16_t>(left));
            f.run_until([] { return false; }, 5.0);
            CHECK(f.timers.waiting());
        }
        CHECK(f.first_wait_at.has_value());
        f.serve(save_of(k_big_save, link.seed));
        CHECK(f.run_until([&] { return f.received().has_value(); }, 120.0));
        CHECK(!f.gave_up.has_value());
        CHECK(!f.dropped_at.has_value());
    }
}

TEST(fetch_timers_lag_a_quiet_host_mid_transfer_is_a_stall)
{
    for (const Link& link : {k_50ms, k_400ms, k_1s})
    {
        LagFetch f(link);
        f.serve(save_of(k_big_save, link.seed));
        CHECK(f.run_until([&] { return f.fetch().session.world_received() >= 1024 * 1024; }, 60.0));
        f.host_quiet = true;
        CHECK(f.run_until([&] { return f.gave_up.has_value(); }, 60.0));
        CHECK(f.gave_up == GiveUp::Stalled);
        const double since = f.gave_up_at - f.last_progress;
        CHECK(since > FetchTimers::k_stall_timeout);
        CHECK(since <= FetchTimers::k_stall_timeout + k_frame + k_eps);
    }
}

TEST(fetch_timers_lag_notices_that_stop_mean_the_host_is_gone)
{
    for (const Link& link : {k_50ms, k_1s})
    {
        LagFetch f(link);
        for (int left = 40; left >= 25; left -= 5)
        {
            f.hold(static_cast<std::uint16_t>(left));
            f.run_until([] { return false; }, 5.0);
        }
        CHECK(f.run_until([&] { return f.gave_up.has_value(); }, 60.0));
        CHECK(f.gave_up == GiveUp::HostSilent);
        const double since = f.gave_up_at - f.last_wait_at;
        CHECK(since > FetchTimers::k_wait_timeout);
        CHECK(since <= FetchTimers::k_wait_timeout + k_frame + k_eps);
        // the client gives up before the host drops it
        CHECK(!f.dropped_at || *f.dropped_at > f.gave_up_at);
    }
}

TEST(fetch_timers_lag_an_endless_intro_is_given_up)
{
    LagFetch f(k_400ms);
    const bool gave_up = f.run_until(
        [&] {
            if (static_cast<long long>(f.lb.now()) % 300 == 0)
            {
                f.hold(30); // every 5 s, so neither side's clock runs out
            }
            return f.gave_up.has_value();
        },
        FetchTimers::k_max_host_wait + 30.0);
    CHECK(gave_up);
    CHECK(f.gave_up == GiveUp::IntroTooLong);
    CHECK(f.first_wait_at.has_value());
    if (f.first_wait_at)
    {
        const double since = f.gave_up_at - *f.first_wait_at;
        CHECK(since > FetchTimers::k_max_host_wait);
        CHECK(since <= FetchTimers::k_max_host_wait + k_frame + k_eps);
    }
    CHECK(!f.dropped_at.has_value());
}

// Over ENet the client gives up before the host drops the silent fetch; over Steam the drop comes first.
TEST(fetch_timers_lag_a_host_that_never_answers)
{
    LagFetch f(k_400ms, k_enet_connect);
    CHECK(f.run_until([&] { return f.gave_up.has_value(); }, 60.0));
    CHECK(f.gave_up == GiveUp::NoAnswer);
    const double limit = f.opened_at + k_enet_connect + FetchTimers::k_answer_grace;
    CHECK(f.gave_up_at > limit);
    CHECK(f.gave_up_at <= limit + k_frame + k_eps);
    CHECK(!f.dropped_at.has_value());
}
