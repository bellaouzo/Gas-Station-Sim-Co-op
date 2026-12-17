#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/ItemMotion.h"
#include "core/sync/ItemTable.h"
#include "SessionLoopback.h"

#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

const Vec3 k_here{100.f, 200.f, 50.f};
const Rot3 k_level{};

ItemRecord resting(std::string cls = "/Game/Items/Food_1.Food_1_C")
{
    return ItemRecord{std::move(cls), k_here, k_level, k_no_player, ItemPhase::Resting};
}

} // namespace

TEST(items_first_hold_wins)
{
    ItemTable t;
    t.put(7, resting());
    CHECK(t.update(2, 7, ItemPhase::Held, k_here, k_level) == ItemVerdict::Accepted);
    CHECK(t.update(3, 7, ItemPhase::Held, k_here, k_level) == ItemVerdict::Refused);
    CHECK(t.update(2, 7, ItemPhase::Held, k_here, k_level) == ItemVerdict::Accepted); // already theirs
    CHECK_EQ(t.find(7)->owner, PlayerId{2});
    CHECK(t.held_by_other(7, 3));
    CHECK(!t.held_by_other(7, 2));
    CHECK(t.update(2, 99, ItemPhase::Held, k_here, k_level) == ItemVerdict::Unknown);
}

TEST(items_only_the_owner_releases_and_rests)
{
    ItemTable t;
    t.put(7, resting());
    t.update(2, 7, ItemPhase::Held, k_here, k_level);
    CHECK(t.update(3, 7, ItemPhase::Moving, k_here, k_level) == ItemVerdict::Refused);
    CHECK(t.update(2, 7, ItemPhase::Moving, k_here, k_level) == ItemVerdict::Accepted);
    CHECK(!t.held_by_other(7, 3)); // moving, not held
    CHECK(t.update(3, 7, ItemPhase::Resting, k_here, k_level) == ItemVerdict::Refused);
    const Vec3 landed{110.f, 205.f, 0.f};
    CHECK(t.update(2, 7, ItemPhase::Resting, landed, k_level) == ItemVerdict::Accepted);
    CHECK_EQ(t.find(7)->owner, k_no_player);
    CHECK_EQ(t.find(7)->pos.x, 110.f);
    // nobody owns a resting item, so nobody can release it again
    CHECK(t.update(2, 7, ItemPhase::Moving, k_here, k_level) == ItemVerdict::Refused);
}

TEST(items_catching_a_moving_item_takes_it_over)
{
    ItemTable t;
    t.put(7, resting());
    t.update(2, 7, ItemPhase::Held, k_here, k_level);
    t.update(2, 7, ItemPhase::Moving, k_here, k_level);
    CHECK(t.update(3, 7, ItemPhase::Held, k_here, k_level) == ItemVerdict::Accepted);
    CHECK_EQ(t.find(7)->owner, PlayerId{3});
    // the thrower's late rest report loses
    CHECK(t.update(2, 7, ItemPhase::Resting, k_here, k_level) == ItemVerdict::Refused);
}

TEST(items_streamed_poses_only_from_the_owner)
{
    ItemTable t;
    t.put(7, resting());
    CHECK(!t.move(2, 7, {1.f, 2.f, 3.f}, k_level));
    t.update(2, 7, ItemPhase::Held, k_here, k_level);
    CHECK(!t.move(3, 7, {1.f, 2.f, 3.f}, k_level));
    CHECK(t.move(2, 7, {1.f, 2.f, 3.f}, k_level));
    CHECK_EQ(t.find(7)->pos.z, 3.f);
}

TEST(items_only_the_owner_removes)
{
    ItemTable t;
    t.put(7, resting());
    CHECK(!t.remove_by(2, 7));
    t.update(2, 7, ItemPhase::Held, k_here, k_level);
    CHECK(!t.remove_by(3, 7));
    CHECK(t.remove_by(2, 7));
    CHECK(t.find(7) == nullptr);
}

TEST(items_a_leaving_players_items_go_to_the_host)
{
    ItemTable t;
    t.put(7, resting());
    t.put(8, resting());
    t.put(9, resting());
    t.update(2, 7, ItemPhase::Held, k_here, k_level);
    t.update(2, 8, ItemPhase::Held, k_here, k_level);
    t.update(2, 8, ItemPhase::Moving, k_here, k_level);
    t.update(3, 9, ItemPhase::Held, k_here, k_level);
    CHECK_EQ(t.hand_over(2, k_host_player), (std::vector<NetId>{7, 8}));
    CHECK_EQ(t.find(7)->owner, k_host_player);
    CHECK(t.find(7)->phase == ItemPhase::Moving);
    CHECK_EQ(t.find(9)->owner, PlayerId{3});
}

TEST(items_unsettled_counts_what_a_save_would_miss)
{
    ItemTable t;
    t.put(7, resting());
    t.put(8, resting());
    t.put(9, resting());
    CHECK_EQ(t.unsettled(k_host_player), std::size_t{0});
    t.update(k_host_player, 7, ItemPhase::Held, k_here, k_level); // the host's own hands: its game saves it
    CHECK_EQ(t.unsettled(k_host_player), std::size_t{0});
    t.update(2, 8, ItemPhase::Held, k_here, k_level);
    t.update(3, 9, ItemPhase::Held, k_here, k_level);
    t.update(3, 9, ItemPhase::Moving, k_here, k_level);
    CHECK_EQ(t.unsettled(k_host_player), std::size_t{2});
    t.update(k_host_player, 7, ItemPhase::Moving, k_here, k_level); // thrown: lands in a moment
    CHECK_EQ(t.unsettled(k_host_player), std::size_t{3});
    t.update(k_host_player, 7, ItemPhase::Resting, k_here, k_level);
    t.update(2, 8, ItemPhase::Moving, k_here, k_level);
    t.update(2, 8, ItemPhase::Resting, k_here, k_level);
    t.update(3, 9, ItemPhase::Resting, k_here, k_level);
    CHECK_EQ(t.unsettled(k_host_player), std::size_t{0});
}

TEST(items_snapshot_and_state_messages_are_valid)
{
    ItemTable t;
    t.put(7, resting());
    t.put(8, resting());
    t.update(2, 8, ItemPhase::Held, k_here, k_level);
    const auto snap = t.snapshot();
    CHECK_EQ(snap.size(), std::size_t{2});
    for (const auto& s : snap)
    {
        CHECK(s.valid());
        CHECK(s.from_world);
    }
    const auto refused = t.state_msg(8, true);
    CHECK(refused.valid() && refused.refused && refused.owner == 2);

    ItemTable mirror;
    mirror.put(8, resting());
    mirror.set_state(t.state_msg(8));
    CHECK_EQ(mirror.find(8)->owner, PlayerId{2});
    CHECK(mirror.held_by_other(8, 3));
}

TEST(items_messages_reject_bad_values)
{
    ItemStateMsg state{7, 2, ItemPhase::Held, k_here, k_level, false};
    CHECK(state.valid());
    state.owner = k_no_player; // held by nobody
    CHECK(!state.valid());
    state.phase = ItemPhase::Resting;
    CHECK(state.valid());
    state.owner = 2; // resting yet owned
    CHECK(!state.valid());
    state.phase = static_cast<ItemPhase>(4);
    CHECK(!state.valid());

    ItemAnnounceMsg announce{1, "/Game/Items/Food_1.Food_1_C", k_here, k_level, false, {}};
    CHECK(announce.valid());
    announce.token = 0;
    CHECK(!announce.valid());

    ItemUpdateMsg update{7, ItemPhase::Moving, k_here, k_level};
    CHECK(update.valid());
    update.pos.x = 1e9f;
    CHECK(!update.valid());
    CHECK(!ItemGoneMsg{}.valid());
    const ItemPose no_id{k_no_entity, k_here, k_level};
    CHECK(!no_id.valid());
}

TEST(items_rest_after_staying_still)
{
    RestDetector r;
    r.start(0.0, k_here, k_level);
    Vec3 p = k_here;
    double t = 0.0;
    for (int i = 0; i < 20; ++i) // falling for a second
    {
        t += 0.05;
        p.z -= 5.f;
        CHECK(!r.sample(t, p, k_level));
    }
    CHECK(!r.sample(t + 0.5, {p.x, p.y, p.z + 0.1f}, k_level)); // settling noise
    CHECK(r.sample(t + 0.5 + RestDetector::k_still_for, p, k_level));
}

TEST(items_rest_gives_up_on_an_item_that_never_stops)
{
    RestDetector r;
    r.start(0.0, k_here, k_level);
    CHECK(!r.sample(1.0, {0.f, 0.f, 0.f}, {0.f, 10.f, 0.f}));
    CHECK(r.sample(RestDetector::k_give_up, {50.f, 0.f, 0.f}, {0.f, 20.f, 0.f}));
}

TEST(items_pose_gate_sends_changes_and_keepalives)
{
    PoseGate g;
    CHECK(g.due(0.0, 0.05, k_here, k_level));
    CHECK(!g.due(0.01, 0.05, {200.f, 0.f, 0.f}, k_level)); // too soon
    CHECK(g.due(0.06, 0.05, {200.f, 0.f, 0.f}, k_level));
    CHECK(!g.due(0.2, 0.05, {200.f, 0.f, 0.f}, k_level)); // unchanged
    CHECK(g.due(0.2, 0.05, {200.f, 0.f, 0.f}, {0.f, 359.f, 0.f}));
    CHECK(g.due(0.2 + PoseGate::k_keepalive, 0.05, {200.f, 0.f, 0.f}, {0.f, 359.f, 0.f}));
}

TEST(items_pose_gate_mark_sent_restarts_the_keepalive)
{
    PoseGate g;
    CHECK(g.due(0.0, 0.0, k_here, k_level));
    g.mark_sent(0.8, {200.f, 0.f, 0.f}, k_level);
    CHECK(!g.due(0.9, 0.0, {200.f, 0.f, 0.f}, k_level)); // already has this pose
    CHECK(!g.due(1.5, 0.0, {200.f, 0.f, 0.f}, k_level)); // keepalive counts from the mark
    CHECK(g.due(1.9, 0.0, {200.f, 0.f, 0.f}, k_level));
}

TEST(items_stream_watch_goes_quiet_once_per_silence)
{
    StreamWatch w;
    w.heard(10.0);
    CHECK(!w.went_quiet(10.0 + StreamWatch::k_silence - 0.1));
    CHECK(w.went_quiet(10.0 + StreamWatch::k_silence));
    CHECK(w.quiet());
    CHECK(!w.went_quiet(30.0));
    // Poses again: it waits a full silence before going quiet a second time.
    w.heard(31.0);
    CHECK(!w.quiet());
    CHECK(!w.went_quiet(32.0));
    CHECK(w.went_quiet(31.0 + StreamWatch::k_silence));
}

TEST(items_pose_moved_wraps_angles)
{
    CHECK(!pose_moved(k_here, {0.f, 179.5f, 0.f}, k_here, {0.f, -179.9f, 0.f}, 1.f, 1.f));
    CHECK(pose_moved(k_here, k_level, {100.f, 200.f, 52.f}, k_level, 1.f, 1.f));
}

TEST(items_session_routes_item_messages)
{
    Loopback lb;
    lb.connect("Ann");
    clear_all(lb, 1);

    lb.client(0).session.send_to_host(ItemAnnounceMsg{5, "/Game/Items/Food_1.Food_1_C", k_here, k_level, false, {}});
    lb.client(0).session.send_to_host_unreliable(ItemTransformsMsg{9, 1, 1.0, {ItemPose{7, k_here, k_level}}});
    lb.client(0).session.send_to_host(ItemGoneMsg{7});
    lb.pump();
    const auto& events = lb.host().events;
    const auto announces = received_of<ItemAnnounceMsg>(events);
    CHECK(announces.size() == 1 && announces[0].from == 2 && announces[0].msg.token == 5);
    const auto moves = received_of<ItemTransformsMsg>(events);
    CHECK(moves.size() == 1 && moves[0].from == 2); // not the sender the client claimed
    const auto gone = received_of<ItemGoneMsg>(events);
    CHECK(gone.size() == 1 && gone[0].from == 2 && gone[0].msg.id == 7);
}

TEST(items_client_gets_host_item_events)
{
    Loopback lb;
    lb.connect("Ann");
    clear_all(lb, 1);
    lb.host().session.broadcast(
        ItemSpawnMsg{7, "/Game/Items/Food_1.Food_1_C", k_here, k_level, 1, ItemPhase::Held, 0, false, {}});
    lb.host().session.broadcast(ItemStateMsg{7, k_no_player, ItemPhase::Resting, k_here, k_level, false});
    lb.host().session.broadcast_unreliable(ItemTransformsMsg{1, 1, 1.0, {ItemPose{7, k_here, k_level}}});
    lb.host().session.broadcast(ItemGoneMsg{7});
    lb.pump();
    const auto& events = lb.client(0).events;
    CHECK_EQ(received_of<ItemSpawnMsg>(events).size(), std::size_t{1});
    CHECK_EQ(received_of<ItemStateMsg>(events).size(), std::size_t{1});
    const auto moves = received_of<ItemTransformsMsg>(events);
    CHECK(moves.size() == 1 && moves[0].from == k_host_player && moves[0].msg.sender == 1);
    const auto gone = received_of<ItemGoneMsg>(events);
    CHECK(gone.size() == 1 && gone[0].msg.id == 7 && gone[0].from == k_host_player);
}

TEST(items_flag_pose_gate_repeats_new_flags_on_a_still_pose)
{
    FlagPoseGate gate;
    const Vec3 pos{10.f, 20.f, 30.f};
    const Rot3 rot{};
    CHECK(gate.due(0.00, pos, rot, 0));
    CHECK(!gate.due(0.05, pos, rot, 0));
    // new flags go out at once and on the next sends, then the still pose waits for the keepalive again
    CHECK(gate.due(0.10, pos, rot, 4));
    for (int i = 1; i <= FlagPoseGate::k_repeats; ++i)
    {
        CHECK(gate.due(0.10 + i * 0.05, pos, rot, 4));
    }
    const double last = 0.10 + FlagPoseGate::k_repeats * 0.05;
    CHECK(!gate.due(last + 0.05, pos, rot, 4));
    CHECK(!gate.due(last + PoseGate::k_keepalive - 0.01, pos, rot, 4));
    CHECK(gate.due(last + PoseGate::k_keepalive + 0.01, pos, rot, 4));
    CHECK(!gate.due(last + PoseGate::k_keepalive + 0.05, pos, rot, 4));
}

TEST(items_flag_pose_gate_sends_a_moving_pose_as_before)
{
    FlagPoseGate gate;
    CHECK(gate.due(0.00, {0.f, 0.f, 0.f}, {}, 2));
    CHECK(gate.due(0.05, {5.f, 0.f, 0.f}, {}, 2));
    CHECK(gate.due(0.10, {10.f, 0.f, 0.f}, {}, 2));
    // the repeats were used up while it moved
    CHECK(!gate.due(0.15, {10.f, 0.f, 0.f}, {}, 2));
    // a pose sent another way with new flags is repeated too
    gate.mark_sent(0.20, {500.f, 0.f, 0.f}, {}, 3);
    CHECK(gate.due(0.25, {500.f, 0.f, 0.f}, {}, 3));
    CHECK(gate.due(0.30, {500.f, 0.f, 0.f}, {}, 3));
    CHECK(!gate.due(0.35, {500.f, 0.f, 0.f}, {}, 3));
}
