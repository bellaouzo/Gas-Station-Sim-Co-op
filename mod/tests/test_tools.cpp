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
    return ToolPart{mesh, false, offset, {10.f, 5.f, 0.f}, {1.f, 1.f, 1.f}};
}

ToolCarryMsg holding(const std::string& tool, std::vector<ToolPart> parts)
{
    return ToolCarryMsg{7, tool, std::move(parts)};
}

bool near(float a, float b)
{
    return std::abs(a - b) < 0.01f;
}

} // namespace

TEST(tools_part_offset_is_in_the_pawn_facing)
{
    const Pose pawn{{100.f, 200.f, 90.f}, {0.f, 90.f, 0.f}, {}};
    // 50 cm in front of a pawn facing +y, 20 cm to its right (-x), 30 cm up.
    const Pose mesh{{80.f, 250.f, 120.f}, {-20.f, 100.f, 5.f}, {}};
    const ToolPart p = part_in_facing(mesh, {2.f, 2.f, 2.f}, pawn);
    CHECK(near(p.offset.x, 50.f));
    CHECK(near(p.offset.y, 20.f));
    CHECK(near(p.offset.z, 30.f));
    CHECK(near(p.rot.pitch, -20.f));
    CHECK(near(p.rot.yaw, 10.f));
    CHECK(near(p.rot.roll, 5.f));
    CHECK(near(p.scale.z, 2.f));
}

TEST(tools_part_yaw_wraps)
{
    const Pose pawn{{}, {0.f, 170.f, 0.f}, {}};
    const Pose mesh{{}, {0.f, -170.f, 0.f}, {}};
    CHECK(near(part_in_facing(mesh, {1.f, 1.f, 1.f}, pawn).rot.yaw, 20.f));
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
    const auto away = r.next(ToolCarryMsg{7, "", {}}, 1.04);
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
    CHECK((ToolCarryMsg{3, "", {}}.valid()));
    CHECK(holding(k_bag, {}).valid()); // a tool whose meshes are still loading
    CHECK(!(ToolCarryMsg{3, "", {part("/Game/Bag.Bag")}}.valid()));
    CHECK(!holding(std::string(600, 'a'), {}).valid());
    CHECK(!holding(k_bag, {part("")}).valid());
    CHECK(!holding(k_bag, {part(std::string(600, 'a'))}).valid());
    CHECK(!holding(k_bag, {part("/Game/Bag.Bag", {5000.f, 0.f, 0.f})}).valid());
    CHECK(!holding(k_bag, {part("/Game/Bag.Bag", {std::nanf(""), 0.f, 0.f})}).valid());
    ToolPart huge = part("/Game/Bag.Bag");
    huge.scale = {1.f, 1000.f, 1.f};
    CHECK(!holding(k_bag, {huge}).valid());
    CHECK(!holding(k_bag, {part("/A.A"), part("/B.B"), part("/C.C"), part("/D.D"), part("/E.E")}).valid());
}

TEST(tools_carry_goes_both_ways)
{
    CHECK(direction_of<ToolCarryMsg>() == Direction::Both);
}
