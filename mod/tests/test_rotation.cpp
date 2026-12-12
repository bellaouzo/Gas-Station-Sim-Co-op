#include "Check.h"
#include "core/Rotation.h"

using namespace gsscoop::core;

TEST(rotation_quat_matches_unreal)
{
    const Quat none = quat_of(Rot3{});
    CHECK_NEAR(none.w, 1.f, 1e-6f);
    CHECK_NEAR(none.z, 0.f, 1e-6f);
    const Quat yaw = quat_of(Rot3{0.f, 90.f, 0.f});
    CHECK_NEAR(yaw.z, 0.70710678f, 1e-5f);
    CHECK_NEAR(yaw.w, 0.70710678f, 1e-5f);
    // FRotator(90, 0, 0).Quaternion() is (0, -0.707, 0, 0.707) in Unreal.
    const Quat pitch = quat_of(Rot3{90.f, 0.f, 0.f});
    CHECK_NEAR(pitch.y, -0.70710678f, 1e-5f);
    CHECK_NEAR(pitch.w, 0.70710678f, 1e-5f);
    const Quat roll = quat_of(Rot3{0.f, 0.f, 90.f});
    CHECK_NEAR(roll.x, -0.70710678f, 1e-5f);
}

TEST(rotation_turn_between_ignores_how_the_rotator_is_spelled)
{
    CHECK_NEAR(turn_between(Rot3{0.f, 180.f, 0.f}, Rot3{0.f, -180.f, 0.f}), 0.f, 0.05f);
    CHECK_NEAR(turn_between(Rot3{0.f, 359.9f, 0.f}, Rot3{0.f, -0.1f, 0.f}), 0.f, 0.05f);
    CHECK_NEAR(turn_between(Rot3{30.f, 10.f, 0.f}, Rot3{150.f, 190.f, 180.f}), 0.f, 0.05f);
    CHECK_NEAR(turn_between(Rot3{0.f, 0.f, 0.f}, Rot3{0.f, -90.f, 0.f}), 90.f, 0.05f);
    CHECK_NEAR(turn_between(Rot3{0.f, -90.f, 0.f}, Rot3{0.f, -90.f, 90.f}), 90.f, 0.05f);
    CHECK_NEAR(turn_between(Rot3{0.f, 0.f, 0.f}, Rot3{0.f, 0.f, 180.f}), 180.f, 0.05f);
}

TEST(rotation_text_shows_pitch_and_roll_only_when_set)
{
    CHECK_EQ(turn_text(Rot3{0.f, -90.f, 0.f}), std::string("yaw -90"));
    CHECK_EQ(turn_text(Rot3{0.2f, 45.f, -0.3f}), std::string("yaw 45"));
    CHECK_EQ(turn_text(Rot3{90.f, 0.f, -180.f}), std::string("yaw 0, pitch 90, roll -180"));
}
