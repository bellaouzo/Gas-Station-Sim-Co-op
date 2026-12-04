#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/ToggleSync.h"

#include <limits>

using namespace gsscoop::core;

namespace
{

const Vec3 k_lever{1520.4f, -380.6f, 95.f};

} // namespace

TEST(toggle_keys_match_within_a_centimetre)
{
    CHECK(toggle_key(1, k_lever) == toggle_key(1, Vec3{1520.2f, -380.9f, 95.1f}));
    CHECK(toggle_key(1, k_lever) != toggle_key(2, k_lever));
    CHECK(toggle_key(1, k_lever) != toggle_key(1, Vec3{1522.f, -380.6f, 95.f}));
}

TEST(toggle_broadcast_sends_new_and_changed_states_once)
{
    ToggleBroadcast b;
    CHECK(b.changed({0, k_lever, 1}));
    CHECK(!b.changed({0, k_lever, 1}));
    CHECK(b.changed({0, k_lever, 0}));
    CHECK(!b.changed({0, k_lever, 0}));
    CHECK(b.changed({1, k_lever, 0})); // another row at the same spot
    b.reset();
    CHECK(b.changed({0, k_lever, 0}));
}

TEST(toggle_target_applies_then_waits_then_writes)
{
    ToggleTargets t;
    const ToggleKey key = toggle_key(0, k_lever);
    CHECK(t.step(key, 0, true, 0.0) == ToggleStep::Done); // no target yet
    t.set({0, k_lever, 1});
    CHECK(t.step(key, 0, true, 1.0) == ToggleStep::Apply);
    CHECK(t.step(key, 0, true, 2.0) == ToggleStep::Wait);
    CHECK(t.step(key, 0, true, 1.0 + ToggleTargets::k_settle) == ToggleStep::Write);
    CHECK(t.step(key, 0, true, 5.0) == ToggleStep::Wait);
    CHECK(t.step(key, 1, true, 5.0) == ToggleStep::Done);
}

TEST(toggle_target_without_write_applies_again_slowly)
{
    ToggleTargets t;
    const ToggleKey key = toggle_key(3, k_lever);
    t.set({3, k_lever, 2});
    CHECK(t.step(key, 0, false, 0.0) == ToggleStep::Apply);
    CHECK(t.step(key, 0, false, ToggleTargets::k_settle) == ToggleStep::Apply);
    CHECK(t.step(key, 0, false, ToggleTargets::k_settle + 1.0) == ToggleStep::Wait);
    CHECK(t.step(key, 0, false, ToggleTargets::k_settle + ToggleTargets::k_retry) == ToggleStep::Apply);
}

TEST(toggle_target_starts_over_when_it_changes_or_matches)
{
    ToggleTargets t;
    const ToggleKey key = toggle_key(0, k_lever);
    t.set({0, k_lever, 1});
    CHECK(t.step(key, 0, true, 0.0) == ToggleStep::Apply);
    t.set({0, k_lever, 1}); // the same state again keeps the wait
    CHECK(t.step(key, 0, true, 1.0) == ToggleStep::Wait);
    t.set({0, k_lever, 0});
    CHECK(t.step(key, 1, true, 1.0) == ToggleStep::Apply);
    CHECK(t.step(key, 0, true, 1.5) == ToggleStep::Done);
    // matched once, so a later difference is applied at once
    CHECK(t.step(key, 1, true, 2.0) == ToggleStep::Apply);
    CHECK(t.size() == 1);
    CHECK(t.all().size() == 1 && t.all()[0].state == 0);
}

TEST(toggle_click_args_round_trip)
{
    const Bytes data = encode_toggle_click({4, k_lever});
    const auto args = decode_toggle_click(data);
    CHECK(args.has_value());
    CHECK(args->row == 4);
    CHECK_NEAR(args->pos.x, k_lever.x, 0.001);
    CHECK_NEAR(args->pos.z, k_lever.z, 0.001);
    CHECK(!args->unlock);
    const auto unlocked = decode_toggle_click(encode_toggle_click({1, k_lever, true}));
    CHECK(unlocked.has_value() && unlocked->row == 1 && unlocked->unlock);
}

TEST(toggle_click_args_reject_bad_input)
{
    CHECK(!decode_toggle_click(encode_toggle_click({k_max_toggle_rows, k_lever})).has_value());
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(!decode_toggle_click(encode_toggle_click({0, {nan, 0.f, 0.f}})).has_value());
    Bytes data = encode_toggle_click({0, k_lever});
    data.push_back(0);
    CHECK(!decode_toggle_click(data).has_value());
    data.resize(5);
    CHECK(!decode_toggle_click(data).has_value());
    data = encode_toggle_click({0, k_lever});
    data.back() = 2;
    CHECK(!decode_toggle_click(data).has_value());
    data.pop_back();
    CHECK(!decode_toggle_click(data).has_value());
}

TEST(toggle_latched_state_is_never_undone)
{
    ToggleTargets t;
    const ToggleKey key = toggle_key(7, k_lever);
    t.set({7, k_lever, 0});
    // opened here by this player's key before the host's state caught up
    CHECK(t.step(key, 1, true, 0.0, true) == ToggleStep::Done);
    CHECK(t.step(key, 1, true, 20.0, true) == ToggleStep::Done);
    CHECK(t.step(key, 1, true, 20.0) == ToggleStep::Apply);
    t.set({7, k_lever, 1});
    CHECK(t.step(key, 0, true, 21.0, true) == ToggleStep::Apply);
    CHECK(t.step(key, 1, true, 22.0, true) == ToggleStep::Done);
}

TEST(world_toggles_msg_rejects_bad_entries)
{
    CHECK(!WorldTogglesMsg{}.valid());
    CHECK((WorldTogglesMsg{{ToggleState{0, k_lever, 1}}}.valid()));
    CHECK(!(ToggleState{k_max_toggle_rows, k_lever, 1}.valid()));
    CHECK(!(ToggleState{0, {3e6f, 0.f, 0.f}, 1}.valid()));
}
