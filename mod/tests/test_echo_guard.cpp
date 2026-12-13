#include "Check.h"
#include "core/sync/EchoGuard.h"

using namespace gsscoop::core;

TEST(echo_guard_waits_only_while_answers_are_due)
{
    EchoGuard g;
    CHECK(!g.waiting(1.0));
    g.sent(1.0);
    CHECK(g.waiting(1.1));
    g.heard();
    CHECK(!g.waiting(1.2));
    g.heard(); // a host value that answered nothing
    g.sent(2.0);
    CHECK(g.waiting(2.1));
}

TEST(echo_guard_counts_every_change_sent)
{
    EchoGuard g;
    g.sent(1.0);
    g.sent(1.2);
    g.sent(1.4);
    g.heard();
    g.heard();
    CHECK(g.waiting(1.5));
    g.heard();
    CHECK(!g.waiting(1.5));
}

TEST(echo_guard_gives_up_on_answers_that_never_come)
{
    EchoGuard g;
    g.sent(1.0);
    g.sent(1.5);
    CHECK(g.waiting(1.5 + EchoGuard::k_settle - 0.01));
    CHECK(!g.waiting(1.5 + EchoGuard::k_settle));
    g.sent(10.0); // the two lost ones no longer count
    g.heard();
    CHECK(!g.waiting(10.1));
    g.sent(11.0);
    g.reset();
    CHECK(!g.waiting(11.1));
}
