#include "Check.h"
#include "core/sync/PlaceStride.h"

using namespace gsscoop::core;

namespace
{

constexpr double k_60fps = 1.0 / 60.0;

} // namespace

TEST(place_stride_near_replicas_move_every_frame)
{
    const Vec3 viewer{100.f, 200.f, 50.f};
    CHECK_EQ(place_stride(viewer, viewer, k_60fps), 1);
    CHECK_EQ(place_stride(viewer, {100.f + k_place_near_cm - 1.f, 200.f, 50.f}, k_60fps), 1);
    CHECK_EQ(place_stride(viewer, {100.f, 200.f - k_place_near_cm + 1.f, 50.f}, 1.0 / 240.0), 1);
}

TEST(place_stride_far_replicas_skip_frames)
{
    const Vec3 viewer{};
    CHECK_EQ(place_stride(viewer, {k_place_near_cm + 100.f, 0.f, 0.f}, k_60fps), 2);
    CHECK_EQ(place_stride(viewer, {0.f, k_place_far_cm + 100.f, 0.f}, k_60fps), 3);
    // frames a little off 1/60 s stay on the same stride
    CHECK_EQ(place_stride(viewer, {k_place_near_cm + 100.f, 0.f, 0.f}, 0.0172), 2);
    CHECK_EQ(place_stride(viewer, {k_place_near_cm + 100.f, 0.f, 0.f}, 0.0160), 2);
    CHECK_EQ(place_stride(viewer, {0.f, k_place_far_cm + 100.f, 0.f}, 0.0172), 3);
}

TEST(place_stride_slow_frames_move_everything)
{
    const Vec3 viewer{};
    const Vec3 far{0.f, 0.f, 3.f * k_place_far_cm};
    CHECK_EQ(place_stride(viewer, far, 1.0 / 30.0), 1);
    CHECK_EQ(place_stride(viewer, far, 0.2), 1);
    CHECK_EQ(place_stride(viewer, far, 0.0), 1);
    CHECK_EQ(place_stride(viewer, far, 1.0 / 1000.0), k_place_max_stride);
}

TEST(place_stride_skip_counts_frames)
{
    PlaceSkip skip;
    int moved = 0;
    for (int frame = 0; frame < 30; ++frame)
    {
        moved += skip.due(3) ? 1 : 0;
    }
    CHECK_EQ(moved, 10);
    for (int frame = 0; frame < 5; ++frame)
    {
        CHECK(skip.due(1));
    }
    // a stride that changes never waits longer than the new one
    skip.due(3);
    CHECK(skip.due(2));
}

TEST(place_stride_skip_staggers_replicas)
{
    PlaceSkip a, b;
    a.stagger(8);
    b.stagger(9);
    int same = 0;
    for (int frame = 0; frame < 12; ++frame)
    {
        const bool moved_a = a.due(2);
        const bool moved_b = b.due(2);
        same += moved_a && moved_b ? 1 : 0;
    }
    CHECK_EQ(same, 0);
}

TEST(place_stride_view_without_a_viewer_moves_everything)
{
    PlaceView view;
    view.frame_seconds = k_60fps;
    CHECK_EQ(view.stride({0.f, 0.f, 9.f * k_place_far_cm}), 1);
    view.known = true;
    CHECK_EQ(view.stride({0.f, 0.f, 9.f * k_place_far_cm}), 3);
}
