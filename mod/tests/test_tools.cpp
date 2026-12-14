#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/ToolHold.h"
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

bool same_turn(const Rot3& a, const Rot3& b)
{
    const Vec3 x{1.f, 0.f, 0.f}, z{0.f, 0.f, 1.f};
    return near(rotate(a, x), rotate(b, x)) && near(rotate(a, z), rotate(b, z));
}

} // namespace

TEST(tools_rotators_match_unreal_axes)
{
    CHECK(near(rotate({0.f, 90.f, 0.f}, {1.f, 0.f, 0.f}), {0.f, 1.f, 0.f}));
    CHECK(near(rotate({90.f, 0.f, 0.f}, {1.f, 0.f, 0.f}), {0.f, 0.f, 1.f}));
    CHECK(near(rotate({0.f, 0.f, -90.f}, {0.f, 1.f, 0.f}), {0.f, 0.f, 1.f}));
    const Rot3 r{-20.f, 100.f, 5.f};
    CHECK(near(unrotate(r, rotate(r, {3.f, -4.f, 5.f})), {3.f, -4.f, 5.f}));
}

TEST(tools_compose_and_relative_undo_each_other)
{
    const Rot3 parent{10.f, -60.f, 20.f};
    const Rot3 child{-35.f, 25.f, 70.f};
    const Rot3 world = compose(parent, child);
    CHECK(same_turn(relative(parent, world), child));
    const Rot3 yaw = compose({0.f, 30.f, 0.f}, {0.f, 45.f, 0.f});
    CHECK(near(yaw.yaw, 75.f));
    CHECK(near(yaw.pitch, 0.f));
}

TEST(tools_part_is_from_the_tool_root)
{
    const Pose tool{{100.f, 200.f, 90.f}, {0.f, 90.f, 0.f}, {}};
    // 50 cm along the tool's forward (+y in the world), 20 cm to its right (-x), 30 cm up.
    const Pose mesh{{80.f, 250.f, 120.f}, {0.f, 100.f, 5.f}, {}};
    const ToolPart p = part_in_tool(mesh, {2.f, 2.f, 2.f}, tool);
    CHECK(near(p.offset, {50.f, 20.f, 30.f}));
    CHECK(same_turn(p.rot, {0.f, 10.f, 5.f}));
    CHECK(near(p.scale.z, 2.f));
    const Pose back = part_pose(tool, p);
    CHECK(near(back.pos, mesh.pos));
    CHECK(same_turn(back.rot, mesh.rot));
}

TEST(tools_part_yaw_wraps)
{
    const Pose tool{{}, {0.f, 170.f, 0.f}, {}};
    const Pose mesh{{}, {0.f, -170.f, 0.f}, {}};
    CHECK(near(part_in_tool(mesh, {1.f, 1.f, 1.f}, tool).rot.yaw, 20.f));
}

TEST(tools_hold_is_found_by_class_name)
{
    CHECK(hold_for({"BigTrashBag_BP_C", "BigTrashBag", "KeyItem"}).style == HoldStyle::Upright);
    CHECK(hold_for({"Broom_BP_C"}).grip_height < 1.f);
    CHECK(hold_for({"Hammer_BP_C", "Hammer", "KeyItem"}).style == HoldStyle::AsSeen);
    CHECK(hold_for({}).style == HoldStyle::AsSeen);
}

TEST(tools_as_seen_keeps_the_view_turn_in_the_facing)
{
    const ToolHold hold;
    const Pose root = tool_root(hold, {-30.f, 10.f, 0.f}, {}, {100.f, 0.f, 50.f}, 90.f);
    CHECK(near(root.pos, {100.f, 0.f, 50.f}));
    CHECK(same_turn(root.rot, {-30.f, 100.f, 0.f}));
}

TEST(tools_upright_hangs_from_the_top)
{
    const ToolHold bag = hold_for({"BigTrashBag"});
    const Box box{{-10.f, -10.f, 0.f}, {10.f, 10.f, 40.f}};
    const Vec3 hand{0.f, 0.f, 100.f};
    const Pose root = tool_root(bag, {50.f, 0.f, 0.f}, box, hand, 0.f);
    // The top middle of the box is at the hand (with the hold's offset), whatever the view turn.
    CHECK(near(part_pose(root, ToolPart{"/B.B", false, "", {0.f, 0.f, 40.f}, {}, {}}).pos,
               {hand.x + bag.offset.x, hand.y + bag.offset.y, hand.z + bag.offset.z}));
    CHECK(near(root.rot.pitch, 0.f));
}

TEST(tools_upright_stands_a_long_tool_on_end)
{
    ToolHold pole;
    pole.style = HoldStyle::Upright;
    pole.grip_height = 0.75f;
    const Box lying{{0.f, -5.f, -5.f}, {120.f, 5.f, 5.f}}; // long along x
    const Pose root = tool_root(pole, {}, lying, {0.f, 0.f, 100.f}, 0.f);
    const Vec3 end = part_pose(root, ToolPart{"/B.B", false, "", {120.f, 0.f, 0.f}, {}, {}}).pos;
    const Vec3 start = part_pose(root, ToolPart{"/B.B", false, "", {0.f, 0.f, 0.f}, {}, {}}).pos;
    CHECK(near(end.z - start.z, 120.f));
    CHECK(near(start.z, 100.f - 90.f));
}

TEST(tools_long_tool_stands_on_the_end_its_holder_sees_ahead)
{
    const ToolHold broom = hold_for({"Broom_BP_C", "Broom", "KeyItem"});
    CHECK(broom.far_end_down);
    const Box lying{{-30.f, -5.f, -5.f}, {120.f, 5.f, 5.f}}; // long along x, the root nearer the low end
    // The tool's +x points ahead of and below the view: the high end is the working end.
    const Rot3 ahead{-40.f, 0.f, 0.f};
    float lean = 0.f;
    CHECK_EQ(down_end(broom, ahead, lying, &lean), 1);
    CHECK(lean > 0.9f);
    // +x up and back toward the eye: the low end works.
    CHECK_EQ(down_end(broom, {140.f, 0.f, 0.f}, lying, nullptr), -1);
    // Across the view, nothing to tell: the low end.
    CHECK_EQ(down_end(broom, {0.f, 90.f, 0.f}, lying, &lean), -1);
    CHECK(lean < 0.2f);
    // Holds without the flag keep the low end whatever the grip.
    CHECK_EQ(down_end(hold_for({"BigTrashBag"}), ahead, lying, nullptr), -1);

    ToolHold pole = broom;
    pole.rot = {};
    pole.offset = {};
    const Vec3 hand{0.f, 0.f, 100.f};
    const Pose root = tool_root(pole, ahead, lying, hand, 0.f, 1);
    const Vec3 high = part_pose(root, ToolPart{"/B.B", false, "", {120.f, 0.f, 0.f}, {}, {}}).pos;
    const Vec3 low = part_pose(root, ToolPart{"/B.B", false, "", {-30.f, 0.f, 0.f}, {}, {}}).pos;
    CHECK(near(low.z - high.z, 150.f));
    CHECK(near(low.z, 100.f + 150.f * 0.25f)); // held three quarters of the way up from the working end
}

TEST(tools_upright_flips_on_any_long_axis)
{
    ToolHold pole;
    pole.style = HoldStyle::Upright;
    pole.grip_height = 1.f;
    const Vec3 hand{0.f, 0.f, 0.f};
    const Box along_y{{-5.f, 0.f, -5.f}, {5.f, 100.f, 5.f}};
    const Box along_z{{-5.f, -5.f, 0.f}, {5.f, 5.f, 100.f}};
    for (const Box& box : {along_y, along_z})
    {
        for (int down : {-1, 1})
        {
            const Pose root = tool_root(pole, {}, box, hand, 30.f, down);
            const Vec3 low = part_pose(root, ToolPart{"/B.B", false, "", box.min, {}, {}}).pos;
            const Vec3 high = part_pose(root, ToolPart{"/B.B", false, "", box.max, {}, {}}).pos;
            const float under = down < 0 ? low.z : high.z;
            const float over = down < 0 ? high.z : low.z;
            CHECK(near(over, 0.f));
            CHECK(near(under, -100.f));
        }
    }
}

TEST(tools_use_motion_turns_about_the_hand)
{
    CHECK(near(use_motion(UseMotion::None, 0.3f, 1.f).pos, {}));
    CHECK(near(use_motion(UseMotion::Sweep, 0.3f, 0.f).rot.roll, 0.f));
    const Pose swing = use_motion(UseMotion::Sweep, 0.2f, 1.f);
    CHECK(std::abs(swing.rot.roll) > 10.f);

    const Vec3 pivot{100.f, 50.f, 90.f};
    const Pose root{{100.f, 50.f, 10.f}, {}}; // hanging 80 under the hand
    const Pose turned = swing_about(root, pivot, 90.f, Pose{{}, {0.f, 0.f, 30.f}});
    // Facing +y, a roll swings the low end sideways along x and lifts it a little.
    CHECK(near(turned.pos.x, 100.f - 80.f * std::sin(30.f * 3.14159265f / 180.f)) ||
          near(turned.pos.x, 100.f + 80.f * std::sin(30.f * 3.14159265f / 180.f)));
    CHECK(near(turned.pos.y, 50.f));
    CHECK(near(turned.pos.z, 90.f - 80.f * std::cos(30.f * 3.14159265f / 180.f)));
    const Pose still = swing_about(root, pivot, 90.f, Pose{});
    CHECK(near(still.pos, root.pos));
    CHECK(same_turn(still.rot, root.rot));
    const Pose moved = swing_about(root, pivot, 90.f, Pose{{10.f, 0.f, 0.f}, {}});
    CHECK(near(moved.pos, {100.f, 60.f, 10.f})); // forward is +y
}

TEST(tools_use_clock_eases_in_and_out)
{
    ToolUseClock c;
    CHECK(!c.at(0.0).has_value());
    c.update(false, 4, 1.0); // a count from before is not a press
    CHECK(!c.at(1.0).has_value());
    c.update(true, 5, 2.0);
    CHECK(c.at(2.0).has_value());
    CHECK(near(c.at(2.0)->weight, 0.f));
    CHECK(near(c.at(2.3)->weight, 1.f));
    CHECK(near(c.at(2.3)->t, 0.3f));
    CHECK(near(c.at(10.0)->weight, 1.f)); // held
    c.update(false, 5, 10.0);
    CHECK(near(c.at(10.0)->weight, 1.f));
    CHECK(c.at(10.0 + ToolUseClock::k_ease_out / 2)->weight < 0.6f);
    CHECK(!c.at(11.0).has_value());
}

TEST(tools_use_clock_plays_a_short_click)
{
    ToolUseClock c;
    c.update(false, 0, 0.0);
    c.update(false, 1, 1.0); // pressed and let go between two sends
    CHECK(c.at(1.2).has_value());
    CHECK(near(c.at(1.0 + ToolUseClock::k_min_use)->weight, 1.f));
    CHECK(!c.at(1.0 + ToolUseClock::k_min_use + ToolUseClock::k_ease_out + 0.01).has_value());
    c.update(false, 1, 3.0);
    CHECK(!c.at(3.0).has_value());
    c.reset();
    c.update(true, 0, 4.0); // the first message already in use
    CHECK(c.at(4.5).has_value());
}

TEST(tools_hand_bone_is_picked_by_name)
{
    CHECK_EQ(pick_hand_bone({"root", "pelvis", "hand_l", "hand_r", "ik_hand_r"}), 3);
    CHECK_EQ(pick_hand_bone({"Bip01", "Bip01 L Hand", "Bip01 R Hand", "Bip01 R Finger0"}), 2);
    CHECK_EQ(pick_hand_bone({"LeftHand", "RightHandThumb1", "RightHand"}), 2);
    CHECK_EQ(pick_hand_bone({"spine", "R_Hand_Twist", "Hand_R_Prop"}), 2);
    CHECK_EQ(pick_hand_bone({"spine", "hand_l", "index_01_r"}), -1);
    CHECK_EQ(pick_hand_bone({}), -1);
}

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
