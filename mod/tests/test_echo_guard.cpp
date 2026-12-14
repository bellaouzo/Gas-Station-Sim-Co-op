#include "Check.h"
#include "core/sync/EchoGuard.h"

#include <cstdint>
#include <limits>

using namespace gsscoop::core;

TEST(echo_guard_waits_for_the_answer_to_its_change)
{
    EchoGuard g;
    ChangeSeq seq;
    CHECK(!g.waiting(1.0));
    g.sent(seq.next(), 1.0);
    CHECK(g.waiting(1.1));
    g.heard(1);
    CHECK(!g.waiting(1.2));
    g.heard(0); // a host value that answered nothing
    g.sent(seq.next(), 2.0);
    CHECK(g.waiting(2.1));
}

TEST(echo_guard_a_host_value_from_elsewhere_is_not_an_answer)
{
    // the host changed the count itself between this change and its answer
    EchoGuard g;
    g.sent(7, 1.0);
    g.heard(0);
    CHECK(g.waiting(1.1));
    g.heard(0);
    CHECK(g.waiting(1.2));
    g.heard(7);
    CHECK(!g.waiting(1.3));
}

TEST(echo_guard_waits_for_the_newest_change)
{
    EchoGuard g;
    ChangeSeq seq;
    const std::uint32_t first = seq.next();
    g.sent(first, 1.0);
    g.sent(seq.next(), 1.2);
    const std::uint32_t last = seq.next();
    g.sent(last, 1.4);
    g.heard(first);
    g.heard(first + 1);
    CHECK(g.waiting(1.5));
    g.heard(last);
    CHECK(!g.waiting(1.5));
}

TEST(echo_guard_gives_up_on_answers_that_never_come)
{
    EchoGuard g;
    g.sent(1, 1.0);
    g.sent(2, 1.5);
    CHECK(g.waiting(1.5 + EchoGuard::k_settle - 0.01));
    CHECK(!g.waiting(1.5 + EchoGuard::k_settle));
    g.sent(3, 10.0);
    g.heard(2); // late; answers an older change
    CHECK(g.waiting(10.1));
    g.heard(3);
    CHECK(!g.waiting(10.1));
    g.sent(4, 11.0);
    g.reset();
    CHECK(!g.waiting(11.1));
}

TEST(echo_guard_numbers_count_up_and_compare_across_the_wrap)
{
    ChangeSeq seq;
    std::uint32_t last = 0;
    for (int i = 0; i < 3; ++i)
    {
        last = seq.next();
    }
    CHECK_EQ(last, std::uint32_t{3});
    EchoGuard g;
    constexpr std::uint32_t k_max = std::numeric_limits<std::uint32_t>::max();
    g.sent(1, 1.0); // the number after k_max
    g.heard(k_max);
    CHECK(g.waiting(1.1));
    g.heard(1);
    CHECK(!g.waiting(1.1));
}

TEST(echo_guard_only_this_players_answers_count)
{
    CHECK_EQ(answered_here(2, 2, 5), std::uint32_t{5});
    CHECK_EQ(answered_here(2, 3, 5), std::uint32_t{0});
    CHECK_EQ(answered_here(2, k_no_player, 0), std::uint32_t{0});
    CHECK_EQ(answered_here(k_no_player, k_no_player, 5), std::uint32_t{0});
}
