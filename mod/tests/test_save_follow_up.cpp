#include "Check.h"
#include "core/session/SaveFollowUp.h"

using namespace gsscoop::core;

TEST(save_follow_up_only_after_a_save_that_missed_something)
{
    SaveFollowUp f;
    CHECK(!f.due(false, 10.0));
    f.on_game_saved(false);
    CHECK(!f.waiting());
    CHECK(!f.due(false, 100.0));
}

TEST(save_follow_up_waits_for_empty_hands_then_a_quiet_moment)
{
    SaveFollowUp f;
    f.on_game_saved(true);
    CHECK(f.waiting());
    CHECK(!f.due(true, 10.0));
    CHECK(!f.due(true, 50.0));
    CHECK(!f.due(false, 60.0));
    CHECK(!f.due(false, 60.0 + SaveFollowUp::k_quiet - 0.1));
    CHECK(!f.due(true, 61.0)); // picked something up again: the quiet time starts over
    CHECK(!f.due(false, 62.0));
    CHECK(f.due(false, 62.0 + SaveFollowUp::k_quiet));
    f.started();
    CHECK(!f.waiting());
    CHECK(!f.due(false, 100.0));
}

TEST(save_follow_up_a_complete_save_meanwhile_ends_the_wait)
{
    SaveFollowUp f;
    f.on_game_saved(true);
    f.on_game_saved(false); // an autosave after everything was put down holds it all
    CHECK(!f.waiting());
    CHECK(!f.due(false, 100.0));
}

TEST(save_follow_up_its_own_save_can_miss_something_again)
{
    SaveFollowUp f;
    f.on_game_saved(true);
    f.due(false, 1.0);
    CHECK(f.due(false, 1.0 + SaveFollowUp::k_quiet));
    f.started();
    f.on_game_saved(true); // a client picked something up in between
    CHECK(f.waiting());
    CHECK(!f.due(true, 10.0));
}

TEST(save_follow_up_retries_a_save_that_could_not_start)
{
    SaveFollowUp f;
    f.on_game_saved(true);
    f.due(false, 0.0);
    CHECK(f.due(false, SaveFollowUp::k_quiet));
    f.failed(SaveFollowUp::k_quiet);
    CHECK(f.waiting());
    CHECK(!f.due(false, SaveFollowUp::k_quiet + 1.0));
    CHECK(f.due(false, SaveFollowUp::k_quiet + SaveFollowUp::k_retry));
    f.reset();
    CHECK(!f.waiting());
}
