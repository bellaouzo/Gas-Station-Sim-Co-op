#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/ToolSync.h"

#include <cmath>
#include <string>

using namespace gsscoop::core;

namespace
{

const std::string k_bag = "/Game/Blueprints/KeyItems/BigTrashBag_BP.BigTrashBag_BP_C";
const std::string k_broom = "/Game/Blueprints/KeyItems/Broom_BP.Broom_BP_C";

ToolPart part(const std::string& mesh, Vec3 offset = {40.f, 10.f, 30.f})
{
    return ToolPart{mesh, false, "", offset, {10.f, 5.f, 0.f}, {1.f, 1.f, 1.f}};
}

ToolCarryMsg holding(const std::string& tool, std::vector<ToolPart> parts)
{
    return ToolCarryMsg{7, tool, {}, std::move(parts)};
}

bool near(float a, float b)
{
    return std::abs(a - b) < 0.01f;
}

bool near(const Vec3& a, const Vec3& b)
{
    return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z);
}

} // namespace

TEST(tools_reporter_sends_changes_only)
{
    ToolReporter r;
    CHECK(!r.next(ToolCarryMsg{}, 0.0).has_value()); // nothing held yet
    ToolCarryMsg bag = holding(k_bag, {part("/Game/Bag.Bag")});
    const auto first = r.next(bag, 1.0);
    CHECK(first.has_value());
    CHECK_EQ(first->sender, k_no_player);
    CHECK(!r.next(bag, 2.0).has_value());
    bag.parts[0].offset.z = 33.f; // under the threshold
    CHECK(!r.next(bag, 3.0).has_value());
    bag.parts[0].offset.z = 40.f;
    CHECK(!r.next(bag, 1.05).has_value()); // too soon
    CHECK(r.next(bag, 3.0).has_value());
    bag.parts[0].rot.pitch = 25.f;
    CHECK(r.next(bag, 4.0).has_value());
    bag.parts[0].rot.roll = 359.f; // the same as -1, under the threshold
    CHECK(!r.next(bag, 4.25).has_value());
    bag.grip.pitch = 20.f;
    CHECK(r.next(bag, 6.0).has_value());
}

TEST(tools_reporter_sends_a_new_tool_or_mesh_at_once)
{
    ToolReporter r;
    CHECK(r.next(holding(k_bag, {part("/Game/Bag.Bag")}), 1.0).has_value());
    CHECK(r.next(holding(k_broom, {part("/Game/Broom.Broom")}), 1.01).has_value());
    CHECK(r.next(holding(k_broom, {part("/Game/Broom.Broom"), part("/Game/Head.Head")}), 1.02).has_value());
    ToolCarryMsg skeletal = holding(k_broom, {part("/Game/Broom.Broom"), part("/Game/Head.Head")});
    skeletal.parts[1].skeletal = true;
    CHECK(r.next(skeletal, 1.03).has_value());
    skeletal.parts[1].anim = "/Game/Anim.Anim_C";
    CHECK(r.next(skeletal, 1.035).has_value());
    const auto away = r.next(ToolCarryMsg{7, "", {}, {}}, 1.04);
    CHECK(away.has_value());
    CHECK(!away->holding());
    CHECK(away->parts.empty());
    CHECK(!r.next(ToolCarryMsg{}, 5.0).has_value());
}

TEST(tools_reporter_sends_use_at_once)
{
    ToolReporter r;
    ToolCarryMsg broom = holding(k_broom, {part("/Game/Broom.Broom")});
    CHECK(r.next(broom, 1.0).has_value());
    broom.in_use = true;
    broom.uses = 1;
    const auto down = r.next(broom, 1.01);
    CHECK(down.has_value());
    CHECK(down->in_use);
    CHECK_EQ(down->uses, std::uint8_t{1});
    CHECK(!r.next(broom, 1.02).has_value());
    broom.in_use = false;
    CHECK(r.next(broom, 1.03).has_value());
    broom.uses = 2;
    CHECK(r.next(broom, 1.04).has_value());
}

TEST(tools_reporter_sends_moves_unreliable_and_the_last_one_again)
{
    ToolReporter r;
    ToolCarryMsg bag = holding(k_bag, {part("/Game/Bag.Bag")});
    const auto first = r.next(bag, 1.0);
    CHECK(first.has_value());
    CHECK(r.channel() == Channel::Reliable); // a new tool has to arrive
    CHECK_EQ(first->seq, std::uint32_t{1});
    CHECK(!r.next(bag, 3.0).has_value()); // nothing moved, nothing to send again
    bag.grip.pitch = 20.f;
    const auto turn = r.next(bag, 4.0);
    CHECK(turn.has_value());
    CHECK(r.channel() == Channel::Unreliable);
    CHECK_EQ(turn->seq, std::uint32_t{2});
    bag.grip.pitch = 40.f;
    CHECK(r.next(bag, 4.25).has_value());
    CHECK(r.channel() == Channel::Unreliable);
    bag.grip.pitch = 42.f; // under the threshold, but it is where the tool rests
    CHECK(!r.next(bag, 4.5).has_value());
    const auto rest = r.next(bag, 4.75);
    CHECK(rest.has_value());
    CHECK(r.channel() == Channel::Reliable);
    CHECK_EQ(rest->seq, std::uint32_t{4});
    CHECK_EQ(rest->grip.pitch, 42.f);
    CHECK(!r.next(bag, 9.0).has_value()); // once
}

TEST(tools_reporter_needs_no_resend_after_an_event)
{
    ToolReporter r;
    ToolCarryMsg bag = holding(k_bag, {part("/Game/Bag.Bag")});
    r.next(bag, 1.0);
    bag.grip.pitch = 20.f;
    CHECK(r.next(bag, 2.0).has_value());
    CHECK(r.channel() == Channel::Unreliable);
    const auto away = r.next(ToolCarryMsg{}, 2.1);
    CHECK(away.has_value());
    CHECK(r.channel() == Channel::Reliable);
    CHECK(!r.next(ToolCarryMsg{}, 5.0).has_value());
    r.reset();
    const auto again = r.next(bag, 6.0);
    CHECK(again.has_value());
    CHECK(again->seq > away->seq); // the count goes on: the others still hold the old number
}

TEST(tools_event_tells_a_move_from_a_change)
{
    ToolCarryMsg a = holding(k_bag, {part("/Game/Bag.Bag")});
    ToolCarryMsg b = a;
    b.grip.yaw = 90.f;
    b.parts[0].offset.x = 50.f;
    b.seq = 9;
    CHECK(!tool_event(a, b));
    b.in_use = true;
    CHECK(tool_event(a, b));
    b = a;
    b.uses = 1;
    CHECK(tool_event(a, b));
    CHECK(tool_event(a, holding(k_broom, {part("/Game/Broom.Broom")})));
    CHECK(tool_event(a, ToolCarryMsg{}));
}

TEST(tools_reporter_reset_sends_again)
{
    ToolReporter r;
    const ToolCarryMsg bag = holding(k_bag, {part("/Game/Bag.Bag")});
    CHECK(r.next(bag, 1.0).has_value());
    r.reset();
    CHECK(r.next(bag, 1.01).has_value());
}

TEST(tools_board_keeps_current_holders)
{
    ToolBoard b;
    b.set(2, holding(k_bag, {part("/Game/Bag.Bag")}));
    b.set(3, holding(k_broom, {part("/Game/Broom.Broom")}));
    b.set(k_no_player, holding(k_broom, {}));
    b.set(3, ToolCarryMsg{});
    CHECK(b.find(2) != nullptr);
    CHECK(b.find(3) == nullptr);
    const auto now = b.snapshot();
    CHECK_EQ(now.size(), std::size_t{1});
    CHECK_EQ(now[0].sender, PlayerId{2});
    CHECK_EQ(now[0].tool_class, k_bag);
    b.remove(2);
    CHECK(b.snapshot().empty());
}

TEST(tools_same_meshes_ignores_placement)
{
    const ToolCarryMsg a = holding(k_bag, {part("/Game/Bag.Bag", {1.f, 2.f, 3.f})});
    const ToolCarryMsg b = holding(k_bag, {part("/Game/Bag.Bag", {9.f, 9.f, 9.f})});
    CHECK(same_meshes(a, b));
    CHECK(!same_meshes(a, holding(k_broom, {part("/Game/Bag.Bag")})));
    CHECK(!same_meshes(a, holding(k_bag, {})));
}

TEST(tools_same_parts_ignores_animation)
{
    ToolPart idle = part("/Game/Hammer.Hammer");
    idle.skeletal = true;
    ToolPart swing = idle;
    swing.anim = "/Game/HammerAnim.HammerAnim_C";
    const ToolCarryMsg a = holding(k_bag, {idle});
    const ToolCarryMsg b = holding(k_bag, {swing});
    CHECK(!same_meshes(a, b));
    CHECK(same_parts(a, b));
    ToolPart rigid = idle;
    rigid.skeletal = false;
    CHECK(!same_parts(a, holding(k_bag, {rigid})));
    CHECK(!same_parts(a, holding(k_broom, {idle})));
    CHECK(!same_parts(a, holding(k_bag, {idle, idle})));
}

TEST(tools_carry_rejects_bad_values)
{
    CHECK(holding(k_bag, {part("/Game/Bag.Bag")}).valid());
    CHECK((ToolCarryMsg{3, "", {}, {}}.valid()));
    CHECK(holding(k_bag, {}).valid()); // a tool whose meshes are still loading
    CHECK(!(ToolCarryMsg{3, "", {}, {part("/Game/Bag.Bag")}}.valid()));
    CHECK(!holding(std::string(600, 'a'), {}).valid());
    CHECK(!holding(k_bag, {part("")}).valid());
    CHECK(!holding(k_bag, {part(std::string(600, 'a'))}).valid());
    CHECK(!holding(k_bag, {part("/Game/Bag.Bag", {5000.f, 0.f, 0.f})}).valid());
    CHECK(!holding(k_bag, {part("/Game/Bag.Bag", {std::nanf(""), 0.f, 0.f})}).valid());
    ToolPart huge = part("/Game/Bag.Bag");
    huge.scale = {1.f, 1000.f, 1.f};
    CHECK(!holding(k_bag, {huge}).valid());
    CHECK(!holding(k_bag, {part("/A.A"), part("/B.B"), part("/C.C"), part("/D.D"), part("/E.E")}).valid());
    ToolPart long_anim = part("/Game/Bag.Bag");
    long_anim.anim = std::string(600, 'a');
    CHECK(!holding(k_bag, {long_anim}).valid());
    ToolCarryMsg bad_grip = holding(k_bag, {part("/Game/Bag.Bag")});
    bad_grip.grip.yaw = std::nanf("");
    CHECK(!bad_grip.valid());
    ToolCarryMsg using_nothing{3, "", {}, {}};
    using_nothing.in_use = true;
    CHECK(!using_nothing.valid());
}

TEST(tools_carry_goes_both_ways)
{
    CHECK(direction_of<ToolCarryMsg>() == Direction::Both);
}

TEST(tools_reporter_marks_moves_pose_only)
{
    ToolReporter r;
    ToolCarryMsg bag = holding(k_bag, {part("/Game/Bag.Bag")});
    CHECK(r.next(bag, 1.0).has_value());
    CHECK(!r.pose_only()); // the others need the paths first
    bag.grip.pitch = 20.f;
    CHECK(r.next(bag, 2.0).has_value());
    CHECK(r.pose_only());
    bag.in_use = true;
    CHECK(r.next(bag, 2.01).has_value());
    CHECK(!r.pose_only());
    bag.grip.pitch = 40.f;
    CHECK(r.next(bag, 3.0).has_value());
    CHECK(r.pose_only());
    const auto rest = r.next(bag, 3.6);
    CHECK(rest.has_value());
    CHECK(r.channel() == Channel::Reliable);
    CHECK(!r.pose_only()); // the resting pose goes out whole
}

TEST(tools_shape_names_the_tool_and_its_meshes_only)
{
    ToolCarryMsg bag = holding(k_bag, {part("/Game/Bag.Bag")});
    ToolCarryMsg moved = bag;
    moved.grip.yaw = 90.f;
    moved.parts[0].offset = {1.f, 2.f, 3.f};
    moved.in_use = true;
    CHECK_EQ(tool_shape(bag), tool_shape(moved));
    ToolCarryMsg animated = bag;
    animated.parts[0].anim = "/Game/Anim.Anim_C";
    CHECK(tool_shape(bag) != tool_shape(animated));
    CHECK(tool_shape(bag) != tool_shape(holding(k_broom, {part("/Game/Bag.Bag")})));
    CHECK(tool_shape(holding(k_bag, {part("/Game/ab.c")})) != tool_shape(holding(k_bag + "/Game/a", {part("b.c")})));
}

TEST(tools_pose_moves_only_the_tool_it_belongs_to)
{
    ToolCarryMsg bag = holding(k_bag, {part("/Game/Bag.Bag")});
    bag.seq = 4;
    ToolCarryMsg moved = bag;
    moved.grip = {10.f, 20.f, 30.f};
    moved.parts[0].offset = {5.f, 6.f, 7.f};
    moved.parts[0].rot = {0.f, 45.f, 0.f};
    moved.seq = 5;
    const ToolPoseMsg pose = pose_of(moved);
    CHECK_EQ(pose.sender, std::uint8_t{7});
    CHECK_EQ(pose.seq, std::uint32_t{5});
    ToolCarryMsg shown = bag;
    CHECK(apply_pose(shown, pose));
    CHECK_EQ(shown.grip.yaw, 20.f);
    CHECK(near(shown.parts[0].offset, {5.f, 6.f, 7.f}));
    CHECK_EQ(shown.parts[0].rot.yaw, 45.f);
    CHECK_EQ(shown.parts[0].mesh, std::string("/Game/Bag.Bag"));
    CHECK_EQ(shown.seq, std::uint32_t{5});
    ToolCarryMsg broom = holding(k_broom, {part("/Game/Bag.Bag")});
    CHECK(!apply_pose(broom, pose));
    CHECK_EQ(broom.grip.yaw, 0.f);
    ToolCarryMsg nothing;
    CHECK(!apply_pose(nothing, pose));
}

TEST(tools_board_takes_poses_for_the_tool_it_has)
{
    ToolBoard board;
    ToolCarryMsg bag = holding(k_bag, {part("/Game/Bag.Bag")});
    ToolCarryMsg moved = bag;
    moved.grip.pitch = 30.f;
    moved.seq = 9;
    CHECK(!board.move(2, pose_of(moved)));
    board.set(2, bag);
    CHECK(board.move(2, pose_of(moved)));
    CHECK_EQ(board.find(2)->grip.pitch, 30.f);
    CHECK_EQ(board.find(2)->seq, std::uint32_t{9}); // a resend of the board is newer than the pose
    CHECK(!board.move(2, pose_of(holding(k_broom, {part("/Game/Bag.Bag")}))));
}

TEST(tools_pose_is_much_smaller_than_the_carry)
{
    ToolCarryMsg bag = holding(k_bag, {part("/Game/Meshes/TrashBag/SM_TrashBag_Big.SM_TrashBag_Big"),
                                       part("/Game/Meshes/TrashBag/SM_TrashBag_Handle.SM_TrashBag_Handle")});
    bag.seq = 3;
    const ToolPoseMsg pose = pose_of(bag);
    CHECK(encode(pose).size() * 4 < encode(bag).size());
    const auto back = decode(encode(pose));
    CHECK(back.has_value());
    const auto& p = std::get<ToolPoseMsg>(*back);
    CHECK_EQ(p.shape, tool_shape(bag));
    CHECK_EQ(p.parts.size(), std::size_t{2});
    CHECK_NEAR(p.parts[1].offset.x, 40.f, 0.25f);
    CHECK(direction_of<ToolPoseMsg>() == Direction::Both);
}
