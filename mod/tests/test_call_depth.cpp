#include "Check.h"
#include "core/CallDepth.h"

using namespace gsscoop::core;

TEST(call_depth_counts_nested_calls)
{
    CallDepth d;
    CHECK(!d.inside(1));
    d.enter(1);
    d.enter(1);
    CHECK_EQ(d.depth(1), 2);
    CHECK(d.leave(1));
    CHECK(d.inside(1));
    CHECK(d.leave(1));
    CHECK(!d.inside(1));
    CHECK(!d.leave(1)); // a post hook without its pre hook
    CHECK_EQ(d.depth(1), 0);
}

TEST(call_depth_a_missed_post_hook_expires_with_its_frame)
{
    CallDepth d;
    d.enter(5);
    CHECK(d.inside(5));
    CHECK(!d.inside(6));
    CHECK(!d.leave(6)); // a late post hook lowers nothing
    d.enter(7);
    CHECK_EQ(d.depth(7), 1);
    CHECK(d.leave(7));
    CHECK(!d.inside(7));
    d.enter(8);
    d.reset();
    CHECK(!d.inside(8));
}
