#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/RepairFeed.h"

using namespace gsscoop::core;

namespace
{

RepairReading wheel(float x = 40.f)
{
    RepairReading r;
    r.vehicle = 31;
    r.part = 1;
    r.kind = 0;
    r.meshes = {RepairMesh{0, ToolPart{"/Game/Wheel.Wheel", false, {}, {x, 0.f, 30.f}, {}}},
                RepairMesh{2, ToolPart{"/Game/Screw.Screw", false, {}, {x, 5.f, 30.f}, {}}}};
    r.hidden = {HiddenPart{1, "WheelMesh"}};
    return r;
}

} // namespace

TEST(repair_feed_sends_the_shape_once_then_poses_that_moved)
{
    RepairFeed f;
    f.read(wheel(), 0.0);
    auto shapes = f.take_shapes();
    CHECK_EQ(shapes.size(), std::size_t{1});
    CHECK(shapes[0].active);
    CHECK(shapes[0].valid());
    CHECK_EQ(shapes[0].meshes.size(), std::size_t{2});
    CHECK(!f.take_poses());

    f.read(wheel(40.05f), 0.1); // under k_move
    CHECK(f.take_shapes().empty());
    CHECK(!f.take_poses());

    auto moved = wheel();
    moved.meshes[1].part.offset.z = 33.f;
    f.read(moved, 0.2);
    CHECK(f.take_shapes().empty());
    const auto poses = f.take_poses();
    CHECK(poses.has_value());
    CHECK_EQ(poses->poses.size(), std::size_t{1});
    CHECK_EQ(poses->poses[0].slot, std::uint8_t{2});
    CHECK(poses->valid());
}

TEST(repair_feed_refreshes_still_poses_and_resends_the_shape)
{
    RepairFeed f;
    f.read(wheel(), 0.0);
    f.take_shapes();
    f.read(wheel(), RepairFeed::k_pose_refresh + 0.1);
    const auto poses = f.take_poses();
    CHECK(poses.has_value());
    CHECK_EQ(poses->poses.size(), std::size_t{2});
    f.read(wheel(), RepairFeed::k_resend + 0.1);
    CHECK_EQ(f.take_shapes().size(), std::size_t{1});
}

TEST(repair_feed_ends_the_old_part_before_a_new_one)
{
    RepairFeed f;
    f.read(wheel(), 0.0);
    f.take_shapes();
    auto other = wheel();
    other.part = 2;
    f.read(other, 0.1);
    const auto shapes = f.take_shapes();
    CHECK_EQ(shapes.size(), std::size_t{2});
    CHECK(!shapes[0].active);
    CHECK_EQ(shapes[0].part, std::uint8_t{1});
    CHECK(shapes[0].valid());
    CHECK(shapes[1].active);
    CHECK_EQ(shapes[1].part, std::uint8_t{2});

    f.read(std::nullopt, 0.2);
    const auto end = f.take_shapes();
    CHECK_EQ(end.size(), std::size_t{1});
    CHECK(!end[0].active);
    CHECK(!f.active());
    f.read(std::nullopt, 0.3);
    CHECK(f.take_shapes().empty());
}

TEST(repair_feed_sends_a_changed_mesh_as_a_new_shape)
{
    RepairFeed f;
    f.read(wheel(), 0.0);
    f.take_shapes();
    auto swapped = wheel();
    swapped.meshes.pop_back();
    f.read(swapped, 0.1);
    const auto shapes = f.take_shapes();
    CHECK_EQ(shapes.size(), std::size_t{1});
    CHECK(shapes[0].active);
    CHECK_EQ(shapes[0].meshes.size(), std::size_t{1});
}

TEST(repair_view_follows_shapes_poses_and_ends)
{
    RepairView v;
    const auto r = wheel();
    const RepairShapeMsg shape{2, r.vehicle, r.part, r.kind, true, r.meshes, r.hidden};
    CHECK(v.on_shape(2, shape, 0.0));
    CHECK(!v.on_shape(2, shape, 1.0)); // a resend changes nothing
    CHECK_EQ(v.activity(2), std::string{"Repairing a wheel"});
    CHECK(v.activity(3).empty());

    const auto poses = v.on_poses(2, RepairPosesMsg{2, 31, 1, 1.0, {RepairMeshPose{2, {1.f, 2.f, 3.f}, {}}}}, 1.1);
    CHECK_EQ(poses.size(), std::size_t{1});
    CHECK_EQ(v.player(2)->shape.meshes[1].part.offset.x, 1.f);
    CHECK(v.on_poses(2, RepairPosesMsg{2, 99, 2, 1.1, {RepairMeshPose{2, {}, {}}}}, 1.2).empty()); // other car
    CHECK(v.on_poses(2, RepairPosesMsg{2, 31, 3, 1.2, {RepairMeshPose{9, {}, {}}}}, 1.3).empty()); // no slot 9

    CHECK(!v.on_shape(2, RepairShapeMsg{2, 31, 5, 0, false}, 1.4)); // another part's end is stale
    CHECK(v.player(2) != nullptr);
    CHECK(v.on_shape(2, RepairShapeMsg{2, 31, 1, 0, false}, 1.5));
    CHECK(v.player(2) == nullptr);
}

TEST(repair_view_drops_a_quiet_player)
{
    RepairView v;
    const auto r = wheel();
    v.on_shape(2, RepairShapeMsg{2, r.vehicle, r.part, r.kind, true, r.meshes, r.hidden}, 0.0);
    CHECK(v.expire(RepairView::k_quiet_for - 1.0).empty());
    const auto gone = v.expire(RepairView::k_quiet_for + 0.5);
    CHECK_EQ(gone.size(), std::size_t{1});
    CHECK(v.players().empty());
}

TEST(repair_shape_checks_its_sizes)
{
    RepairShapeMsg msg{2, 31, 1, 0, true};
    CHECK(msg.valid());
    msg.kind = 7;
    CHECK(!msg.valid());
    msg.kind = 0;
    msg.active = false;
    msg.hidden = {HiddenPart{0, "Mesh"}};
    CHECK(!msg.valid()); // an end carries nothing
    CHECK(!(HiddenPart{0, ""}.valid()));
    CHECK(!(RepairShapeMsg{2, k_no_entity, 1, 0, true}.valid()));
}

TEST(repair_feed_resends_scratches_as_they_fade)
{
    RepairFeed f;
    auto r = wheel();
    r.kind = k_garage_scratches;
    r.decals = {RepairDecal{
        0, "/Game/MI_Scratch.MI_Scratch", {100.f, 50.f, 60.f}, {}, {1.f, 1.f, 1.f}, {4.f, 20.f, 10.f}, 1.f}};
    f.read(r, 0.0);
    const auto first = f.take_shapes();
    CHECK_EQ(first.size(), std::size_t{1});
    CHECK_EQ(first[0].decals.size(), std::size_t{1});
    CHECK(first[0].decals[0].valid());

    r.decals[0].opacity = 0.95f; // under k_fade_step
    f.read(r, 0.1);
    CHECK(f.take_shapes().empty());
    r.decals[0].opacity = 0.85f;
    f.read(r, 0.2);
    const auto faded = f.take_shapes();
    CHECK_EQ(faded.size(), std::size_t{1});
    CHECK_EQ(faded[0].decals[0].opacity, 0.85f);

    r.decals.clear(); // rubbed off
    f.read(r, 0.3);
    CHECK_EQ(f.take_shapes().size(), std::size_t{1});
}

TEST(repair_decal_checks_its_values)
{
    RepairDecal d{0, "/Game/MI_Scratch.MI_Scratch", {}, {}, {1.f, 1.f, 1.f}, {4.f, 20.f, 10.f}, 0.5f};
    CHECK(d.valid());
    d.opacity = 1.5f;
    CHECK(!d.valid());
    d.opacity = 0.5f;
    d.material.clear();
    CHECK(!d.valid());
    d.material = "/Game/MI_Scratch.MI_Scratch";
    d.offset.x = 5000.f;
    CHECK(!d.valid());
}
