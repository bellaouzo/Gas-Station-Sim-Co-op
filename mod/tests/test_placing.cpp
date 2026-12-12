#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/PlacementSync.h"

#include <limits>
#include <map>
#include <set>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_shelf = "/Game/Blueprints/Buildings/Shelf/SmallStandFood_lvl1.SmallStandFood_lvl1_C";
const std::string k_clock =
    "/Game/Blueprints/Buildings/A_Decoration/InDoorElements/Decoration_Clock.Decoration_Clock_C";

PieceRecord at(const std::string& cls, float x, float yaw = 0.f, bool from_level = false)
{
    return PieceRecord{cls, Vec3{x, 0.f, 0.f}, Rot3{0.f, yaw, 0.f}, from_level};
}

PieceSeen seen(EntityHandle h, const std::string& cls, float x, float yaw = 0.f, bool settled = true)
{
    return PieceSeen{h, at(cls, x, yaw), settled, false};
}

} // namespace

TEST(placing_place_args_round_trip)
{
    const PlaceArgs in{0x02000003u, k_shelf, {100.f, -50.f, 12.5f}, {0.f, 90.f, 0.f}};
    const auto out = decode_place(encode_place(in));
    CHECK(out.has_value());
    if (out)
    {
        CHECK_EQ(out->token, in.token);
        CHECK_EQ(out->piece_class, k_shelf);
        CHECK_EQ(out->pos.y, -50.f);
        CHECK_EQ(out->rot.yaw, 90.f);
    }
}

TEST(placing_place_args_reject_bad_input)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(!decode_place(encode_place(PlaceArgs{0, k_shelf, {}, {}})));
    CHECK(!decode_place(encode_place(PlaceArgs{1, "/Script/GSS2.Shelf", {}, {}})));
    CHECK(!decode_place(encode_place(PlaceArgs{1, "", {}, {}})));
    CHECK(!decode_place(encode_place(PlaceArgs{1, k_shelf, {nan, 0.f, 0.f}, {}})));
    CHECK(!decode_place(encode_place(PlaceArgs{1, k_shelf, {3e6f, 0.f, 0.f}, {}})));
    Bytes padded = encode_place(PlaceArgs{1, k_shelf, {}, {}});
    padded.push_back(0);
    CHECK(!decode_place(padded));
    Bytes cut = encode_place(PlaceArgs{1, k_shelf, {}, {}});
    cut.pop_back();
    CHECK(!decode_place(cut));
}

TEST(placing_move_args_round_trip_and_reject)
{
    const auto out = decode_move(encode_move(MoveArgs{{1.f, 2.f, 3.f}, {0.f, -45.f, 0.f}}));
    CHECK(out.has_value());
    if (out)
    {
        CHECK_EQ(out->pos.z, 3.f);
        CHECK_EQ(out->rot.yaw, -45.f);
    }
    const float inf = std::numeric_limits<float>::infinity();
    CHECK(!decode_move(encode_move(MoveArgs{{}, {0.f, inf, 0.f}})));
    CHECK(!decode_move(Bytes{}));
}

TEST(placing_piece_class_must_be_content)
{
    CHECK(plausible_piece_class(k_shelf));
    CHECK(plausible_piece_class("/DLC008_RVCamp/Decor/Chair.Chair_C"));
    CHECK(!plausible_piece_class("/Script/GSS2.DecorationBase"));
    CHECK(!plausible_piece_class("Decoration_Clock_C"));
    CHECK(!plausible_piece_class("/Game/Maps/DemoMapka.DemoMapka:PersistentLevel.Decoration_Clock_3"));
    CHECK(!plausible_piece_class("/Game/../Secret.Secret_C"));
    CHECK(!plausible_piece_class("/Game/NoDot"));
}

TEST(placing_same_pose_allows_noise_and_wraps_yaw)
{
    CHECK(same_pose(at(k_shelf, 0.f, 359.9f), at(k_shelf, 1.f, -0.2f)));
    CHECK(!same_pose(at(k_shelf, 0.f), at(k_shelf, 3.f)));
    CHECK(!same_pose(at(k_shelf, 0.f, 0.f), at(k_shelf, 0.f, 90.f)));
    CHECK(same_pose(at(k_shelf, 0.f, 180.f), at(k_shelf, 0.f, -180.f)));
}

TEST(placing_same_pose_sees_pitch_and_roll)
{
    PieceRecord flat = at(k_clock, 0.f, -90.f);
    PieceRecord tilted = flat;
    tilted.rot.roll = 90.f;
    CHECK(!same_pose(flat, tilted));
    tilted.rot = Rot3{0.f, -90.f, 0.3f};
    CHECK(same_pose(flat, tilted));
    // The same turn written another way, as the engine may read it back.
    PieceRecord a = at(k_clock, 0.f);
    a.rot = Rot3{20.f, 30.f, 0.f};
    PieceRecord b = at(k_clock, 0.f);
    b.rot = Rot3{160.f, 210.f, 180.f};
    CHECK(same_pose(a, b));
}

TEST(placing_a_pose_applied_from_the_host_is_not_a_move_here)
{
    // The host says yaw -90 and the game here keeps the piece at yaw 0.
    PlacementSync t;
    t.put(1, at(k_clock, 0.f, -90.f));
    t.bind(1, 10, true);
    t.applied(1, Vec3{}, Rot3{0.f, 0.f, 0.f});
    const std::vector<PieceSeen> stuck{seen(10, k_clock, 0.f, 0.f)};
    CHECK(t.moved(stuck).empty());
    CHECK(t.moved(stuck).empty());
    // A player then really moves it.
    const std::vector<PieceSeen> moved{seen(10, k_clock, 300.f, 45.f)};
    const auto m = t.moved(moved);
    CHECK_EQ(m.size(), std::size_t{1});
    CHECK_EQ(m.front().second.record.rot.yaw, 45.f);
}

TEST(placing_applied_pose_is_forgotten_on_a_new_pose)
{
    PlacementSync t;
    t.put(1, at(k_shelf, 0.f, -2.f));
    t.bind(1, 10, true);
    t.applied(1, Vec3{}, Rot3{});
    const std::vector<PieceSeen> scan{seen(10, k_shelf, 0.f, 0.f)};
    CHECK(t.moved(scan).empty());
    t.set_pose(1, Vec3{}, Rot3{0.f, 30.f, 0.f});
    CHECK_EQ(t.moved(scan).size(), std::size_t{1});
    t.applied(1, Vec3{}, Rot3{});
    t.put(1, at(k_shelf, 0.f, 30.f));
    CHECK_EQ(t.moved(scan).size(), std::size_t{1});
    t.applied(1, Vec3{}, Rot3{});
    t.bind(1, 11, true);
    CHECK_EQ(t.moved({seen(11, k_shelf, 0.f, 0.f)}).size(), std::size_t{1});
    t.applied(7, Vec3{}, Rot3{}); // no such piece
    CHECK(t.find(7) == nullptr);
}

TEST(placing_applied_pose_that_stuck_needs_nothing)
{
    PlacementSync t;
    t.put(1, at(k_shelf, 0.f, 90.f));
    t.bind(1, 10, true);
    t.applied(1, Vec3{}, Rot3{0.f, 90.f, 0.f});
    CHECK(t.moved({seen(10, k_shelf, 0.f, 90.f)}).empty());
    CHECK_EQ(t.moved({seen(10, k_shelf, 0.f, -90.f)}).size(), std::size_t{1});
}

TEST(placing_messages_check_their_fields)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK((PieceSpawnMsg{1, k_shelf, {}, {}, 0, false}.valid()));
    CHECK(!(PieceSpawnMsg{0, k_shelf, {}, {}, 0, false}.valid()));
    CHECK(!(PieceSpawnMsg{1, "", {}, {}, 0, false}.valid()));
    CHECK(!(PieceSpawnMsg{1, k_shelf, {nan, 0.f, 0.f}, {}, 0, false}.valid()));
    CHECK(!(PieceMoveMsg{0, {}, {}}.valid()));
    CHECK(!(PieceMoveMsg{1, {}, {nan, 0.f, 0.f}}.valid()));
    CHECK((PieceMoveMsg{1, {}, {}}.valid()));
    CHECK(!(PieceGoneMsg{0}.valid()));
}

TEST(placing_messages_go_the_right_way)
{
    CHECK(direction_of<PieceSpawnMsg>() == Direction::ToClient);
    CHECK(direction_of<PieceMoveMsg>() == Direction::ToClient);
    CHECK(direction_of<PieceGoneMsg>() == Direction::ToClient);
    CHECK(direction_of<PiecesSyncedMsg>() == Direction::ToClient);
}

TEST(placing_spawn_round_trips)
{
    const PieceRecord r{k_clock, {10.f, 20.f, 30.f}, {0.f, 180.f, 0.f}, true};
    const auto out = decode(encode(Message{piece_spawn_msg(7, r, 0x03000001u)}));
    const auto* msg = out ? std::get_if<PieceSpawnMsg>(&*out) : nullptr;
    CHECK(msg != nullptr);
    if (msg)
    {
        CHECK_EQ(msg->id, NetId{7});
        CHECK_EQ(msg->token, 0x03000001u);
        const PieceRecord back = record_of(*msg);
        CHECK_EQ(back.piece_class, k_clock);
        CHECK(back.from_level);
        CHECK(same_pose(back, r));
    }
}

TEST(placing_strangers_skip_bound_and_unsettled)
{
    PlacementSync t;
    t.put(1, at(k_shelf, 0.f));
    t.bind(1, 10, true);
    const std::vector<PieceSeen> scan{seen(10, k_shelf, 0.f), seen(11, k_clock, 50.f),
                                      seen(12, k_clock, 90.f, 0.f, false)};
    const auto s = t.strangers(scan);
    CHECK_EQ(s.size(), std::size_t{1});
    CHECK_EQ(s.front().handle, EntityHandle{11});
}

TEST(placing_moved_only_when_settled_somewhere_else)
{
    PlacementSync t;
    t.put(1, at(k_shelf, 0.f));
    t.bind(1, 10, true);
    t.put(2, at(k_clock, 100.f));
    t.bind(2, 20, true);
    t.put(3, at(k_clock, 200.f));
    t.bind(3, 30, true);
    const std::vector<PieceSeen> scan{seen(10, k_shelf, 0.5f), seen(20, k_clock, 160.f, 90.f),
                                      seen(30, k_clock, 500.f, 0.f, false)};
    const auto m = t.moved(scan);
    CHECK_EQ(m.size(), std::size_t{1});
    CHECK_EQ(m.front().first, NetId{2});
    CHECK_EQ(m.front().second.record.pos.x, 160.f);
    t.set_pose(2, m.front().second.record.pos, m.front().second.record.rot);
    CHECK(t.moved(scan).empty());
}

TEST(placing_vanished_and_removable)
{
    PlacementSync t;
    t.put(1, at(k_shelf, 0.f));
    t.bind(1, 10, true);
    t.put(2, at(k_shelf, 100.f, 0.f, true));
    t.bind(2, 20, false);
    t.put(3, at(k_clock, 0.f));
    const auto gone = t.vanished({seen(30, k_clock, 0.f)});
    CHECK_EQ(gone.size(), std::size_t{2});
    CHECK(t.removable(1));
    CHECK(!t.removable(2));
    // A different class at a freed address is a different piece.
    CHECK_EQ(t.vanished({seen(10, k_clock, 0.f), seen(20, k_shelf, 100.f)}).size(), std::size_t{1});

    PieceSeen level = seen(5, k_shelf, 0.f);
    level.record.from_level = true;
    CHECK(!removable(level));
    level.persistent = true;
    CHECK(removable(level));
    CHECK(removable(seen(6, k_shelf, 0.f)));
}

TEST(placing_due_waits_and_skips_level_and_ignored)
{
    PlacementSync t;
    PieceSeen level = seen(12, k_shelf, 0.f);
    level.record.from_level = true;
    const std::vector<PieceSeen> strangers{seen(11, k_clock, 0.f), level, seen(13, k_clock, 40.f)};
    t.ignore(13);
    CHECK(t.due(strangers, 10.0, 1.0).empty());
    const auto due = t.due(strangers, 11.5, 1.0);
    CHECK_EQ(due.size(), std::size_t{1});
    CHECK_EQ(due.front().handle, EntityHandle{11});
    CHECK(t.due(strangers, 12.0, 1.0).empty());
    t.forget_stranger(11);
    CHECK(t.due(strangers, 12.0, 1.0).empty());
    CHECK_EQ(t.due(strangers, 13.5, 1.0).size(), std::size_t{1});
}

TEST(placing_tokens_are_unique_and_taken_once)
{
    PlacementSync t;
    const std::uint32_t a = t.next_token(2);
    const std::uint32_t b = t.next_token(2);
    PlacementSync other;
    const std::uint32_t c = other.next_token(3);
    CHECK(a != b);
    CHECK(a != c);
    CHECK_EQ(a >> 24, 2u);
    t.expect(a, 55);
    CHECK_EQ(*t.take_token(a), EntityHandle{55});
    CHECK(!t.take_token(a));
}

TEST(placing_match_pairs_nearest_of_the_same_class)
{
    const std::map<NetId, PieceRecord> wanted{{1, at(k_shelf, 0.f)}, {2, at(k_shelf, 100.f)}, {3, at(k_clock, 0.f)}};
    const std::vector<PieceSeen> found{seen(10, k_shelf, 95.f), seen(11, k_shelf, 10.f), seen(12, k_clock, 300.f)};
    const auto m = match_pieces(wanted, found, 50.f);
    CHECK_EQ(m.size(), std::size_t{2});
    std::map<NetId, EntityHandle> by_id;
    for (const auto& x : m)
    {
        by_id[x.id] = x.handle;
    }
    CHECK_EQ(by_id[1], EntityHandle{11});
    CHECK_EQ(by_id[2], EntityHandle{10});
}

TEST(placing_rebinding_a_handle_moves_it)
{
    PlacementSync t;
    t.put(1, at(k_shelf, 0.f));
    t.put(2, at(k_shelf, 0.f));
    t.bind(1, 10, true);
    t.bind(2, 10, true);
    CHECK_EQ(t.id_of(10), NetId{2});
    CHECK(!t.handle_of(1));
    CHECK_EQ(t.unbound().size(), std::size_t{1});
    t.remove(2);
    CHECK_EQ(t.id_of(10), k_no_entity);
    CHECK_EQ(t.size(), std::size_t{1});
}
