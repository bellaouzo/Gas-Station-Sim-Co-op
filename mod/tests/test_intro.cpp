#include "Check.h"
#include "core/session/IntroState.h"

using gsscoop::core::IntroState;
using Phase = IntroState::Phase;

TEST(intro_new_game_runs_until_the_game_starts)
{
    IntroState s;
    s.on_world_seen(true, false, false, 10.0);
    CHECK(s.new_game() && s.running() && s.phase() == Phase::Running);
    CHECK(s.holds_world(30.0));
    CHECK_EQ(s.seconds_left(10.0), static_cast<std::uint16_t>(66)); // 55.5 + 8 + 2, rounded up

    s.on_sequence_finished(66.0);
    CHECK(s.phase() == Phase::WakingUp && s.running());
    CHECK_EQ(s.seconds_left(66.0), static_cast<std::uint16_t>(10));

    s.on_game_started(74.0);
    CHECK(s.phase() == Phase::Done && !s.running());
    // the host saves k_save_delay after StartGame; requests wait until then
    CHECK(s.holds_world(75.0));
    CHECK(!s.holds_world(74.0 + IntroState::k_save_delay));
    CHECK_EQ(s.seconds_left(80.0), static_cast<std::uint16_t>(0));
    CHECK(s.fresh(80.0));
    CHECK(!s.fresh(74.0 + IntroState::k_fresh_seconds));
}

TEST(intro_loaded_save_or_another_map_has_none)
{
    IntroState loaded;
    loaded.on_world_seen(true, true, false, 1.0);
    CHECK(!loaded.new_game() && loaded.phase() == Phase::None && !loaded.holds_world(1.0));
    loaded.on_game_started(5.0); // StartGame on a loaded save is not an intro's end
    CHECK(!loaded.fresh(5.0));

    IntroState loading;
    loading.on_world_seen(true, false, true, 1.0); // no InitLoadGame seen, but the game says it is loading
    CHECK(!loading.new_game() && !loading.running());

    IntroState island;
    island.on_world_seen(false, false, false, 1.0);
    CHECK(island.new_game() && island.phase() == Phase::Done);
    CHECK(!island.holds_world(1.0) && !island.fresh(1.0));
}

TEST(intro_hooks_count_without_the_first_tick)
{
    IntroState s;
    s.on_begin_play(false, 2.0);
    CHECK(s.running());
    s.on_world_seen(true, true, true, 3.0); // the tick that follows changes nothing
    CHECK(s.phase() == Phase::Running);

    IntroState missed;
    missed.on_sequence_finished(60.0); // the start was missed, but the cutscene ended
    CHECK(missed.new_game() && missed.phase() == Phase::WakingUp);

    IntroState save;
    save.on_begin_play(true, 2.0);
    CHECK(!save.running());
}

TEST(intro_gives_up_on_missing_hooks_and_resets_per_map)
{
    IntroState s;
    s.on_world_seen(true, false, false, 0.0);
    CHECK(!s.tick(IntroState::k_running_limit));
    CHECK(s.tick(IntroState::k_running_limit + 1.0));
    CHECK(s.phase() == Phase::Done && !s.running());
    CHECK(s.holds_world(IntroState::k_running_limit + 1.5));

    s.on_map_load();
    CHECK(!s.seen() && !s.new_game() && s.phase() == Phase::None && !s.fresh(0.0));

    s.on_sequence_finished(10.0);
    CHECK(s.tick(10.0 + IntroState::k_waking_limit + 1.0));
    CHECK(s.phase() == Phase::Done);
}
