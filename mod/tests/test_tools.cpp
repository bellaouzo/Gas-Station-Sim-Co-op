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
    CHECK(!r.next(bag, 5.0).has_value());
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
}

TEST(tools_carry_goes_both_ways)
{
    CHECK(direction_of<ToolCarryMsg>() == Direction::Both);
}
