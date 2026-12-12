#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/StorySync.h"

#include <cstdint>
#include <variant>

using namespace gsscoop::core;

TEST(story_cue_round_trips_and_refuses_bad_values)
{
    const StoryCueMsg call{StoryCueKind::PhoneCall, 2, true, 3};
    const auto back = decode(encode(call));
    CHECK(back && std::holds_alternative<StoryCueMsg>(*back));
    const auto& cue = std::get<StoryCueMsg>(*back);
    CHECK(cue.kind == StoryCueKind::PhoneCall && cue.arg == 2 && cue.flag && cue.player == 3);

    CHECK(!decode(encode(StoryCueMsg{StoryCueKind::PhoneCall, k_phone_call_not_set, false, 2})));
    CHECK(!decode(encode(StoryCueMsg{StoryCueKind::PrologueEnd, 1, false, 2})));
    CHECK(!decode(encode(StoryCueMsg{StoryCueKind::PrologueEnd, 0, true, 2})));
    CHECK(!decode(encode(StoryCueMsg{static_cast<StoryCueKind>(9), 0, false, 2})));
    CHECK(decode(encode(StoryCueMsg{StoryCueKind::PrologueEnd, 0, false, 1})));
}

TEST(story_state_round_trips)
{
    const auto back = decode(encode(StoryStateMsg{true, 42}));
    CHECK(back && std::get<StoryStateMsg>(*back) == (StoryStateMsg{true, 42}));
}

TEST(cue_log_shows_a_moment_once_per_window)
{
    CueLog log;
    CHECK(log.first(StoryCueKind::PhoneCall, 0, 10.0));
    CHECK(!log.first(StoryCueKind::PhoneCall, 0, 11.0));
    CHECK(log.first(StoryCueKind::PhoneCall, 2, 11.0));
    CHECK(log.first(StoryCueKind::PrologueEnd, 0, 11.0));
    CHECK(!log.first(StoryCueKind::PhoneCall, 0, 10.0 + k_cue_repeat_window - 0.1));
    CHECK(log.first(StoryCueKind::PhoneCall, 0, 10.0 + k_cue_repeat_window));
    log.reset();
    CHECK(log.first(StoryCueKind::PhoneCall, 2, 12.0));
}

TEST(ring_debounce_rings_at_once_and_stops_after_quiet)
{
    RingDebounce ring;
    CHECK(!ring.observe(false, 0.0));
    CHECK(ring.observe(true, 1.0));
    CHECK(ring.observe(false, 1.5));
    CHECK(ring.observe(true, 2.0));
    CHECK(ring.observe(false, 2.0 + k_ring_quiet - 0.1));
    CHECK(!ring.observe(false, 2.0 + k_ring_quiet));
    CHECK(!ring.ringing());
}

TEST(ring_follow_waits_for_the_local_game_then_corrects_once)
{
    RingFollow follow;
    CHECK(follow.decide(false, false, 0.0) == RingAction::None);
    CHECK(follow.decide(true, false, 1.0) == RingAction::None);
    CHECK(follow.decide(true, false, 1.0 + k_ring_grace - 0.1) == RingAction::None);
    CHECK(follow.decide(true, false, 1.0 + k_ring_grace) == RingAction::Start);
    CHECK(follow.decide(true, false, 1.0 + k_ring_grace + 1.0) == RingAction::None);
    CHECK(follow.decide(true, false, 1.0 + k_ring_grace + k_ring_retry) == RingAction::Start);
    // Agreeing again clears it, so the next difference waits its grace again.
    CHECK(follow.decide(true, true, 20.0) == RingAction::None);
    CHECK(follow.decide(false, true, 21.0) == RingAction::None);
    CHECK(follow.decide(false, true, 21.0 + k_ring_grace) == RingAction::Stop);
}

TEST(ring_follow_leaves_a_difference_the_game_fixes_itself)
{
    RingFollow follow;
    CHECK(follow.decide(false, true, 0.0) == RingAction::None);
    CHECK(follow.decide(false, false, 1.0) == RingAction::None);
    CHECK(follow.decide(false, true, 2.0) == RingAction::None);
    CHECK(follow.decide(false, true, 2.0 + k_ring_grace) == RingAction::Stop);
}

TEST(scene_plan_plays_a_requested_scene_once_the_player_is_free)
{
    ScenePlan plan;
    CHECK(plan.requested(0.0));
    CHECK(!plan.requested(1.0));
    CHECK(plan.pending() && !plan.played());
    CHECK(plan.step(false, 5.0) == SceneStep::Wait);
    CHECK(plan.step(true, 6.0) == SceneStep::Play);
    CHECK(plan.played() && !plan.pending());
    CHECK(plan.step(true, 7.0) == SceneStep::Wait);
    CHECK(!plan.requested(8.0));
}

TEST(scene_plan_ignores_a_request_after_its_own_scene)
{
    ScenePlan plan;
    plan.started_here(3.0);
    CHECK(plan.played());
    CHECK(!plan.requested(4.0));
    CHECK(!plan.pending());
}

TEST(scene_plan_gives_up_on_a_busy_player)
{
    ScenePlan plan;
    CHECK(plan.requested(10.0));
    CHECK(plan.step(false, 10.0 + k_scene_max_wait - 1.0) == SceneStep::Wait);
    CHECK(plan.step(false, 10.0 + k_scene_max_wait) == SceneStep::GiveUp);
    CHECK(plan.given_up() && !plan.pending() && !plan.played());
    CHECK(!plan.requested(200.0));
    CHECK(!plan.unlock_due(1000.0));
}

TEST(scene_plan_checks_the_player_once_after_the_end)
{
    ScenePlan plan;
    plan.started_here(0.0);
    CHECK(!plan.unlock_due(30.0));
    plan.ended(40.0);
    CHECK(plan.ended());
    CHECK(!plan.unlock_due(40.0 + k_scene_unlock_after - 0.1));
    CHECK(plan.unlock_due(40.0 + k_scene_unlock_after));
    CHECK(!plan.unlock_due(100.0));
}

TEST(scene_plan_checks_the_player_when_the_end_never_comes)
{
    ScenePlan plan;
    CHECK(plan.requested(0.0));
    CHECK(plan.step(true, 1.0) == SceneStep::Play);
    CHECK(!plan.unlock_due(1.0 + k_scene_max_length - 1.0));
    CHECK(plan.unlock_due(1.0 + k_scene_max_length));
    CHECK(!plan.unlock_due(1.0 + k_scene_max_length + 1.0));
    plan.reset();
    CHECK(!plan.played() && !plan.unlock_due(5000.0));
}

TEST(vip_mark_log_marks_each_objective_and_vip_once)
{
    VipMarkLog log;
    CHECK(!log.due(0, 5));
    CHECK(!log.due(100, k_no_entity));
    CHECK(log.due(100, 5));
    log.marked(100, 5);
    CHECK(!log.due(100, 5));
    CHECK(log.due(100, 6));
    CHECK(log.due(200, 5));
    log.reset();
    CHECK(log.due(100, 5));
}
