#pragma once
#include "Types.h"

#include <string>

namespace gsscoop::core
{

struct Quat
{
    float x{}, y{}, z{}, w{1.f};
};

// Unreal's FRotator::Quaternion.
Quat quat_of(const Rot3& rot);
// Degrees between two orientations, however each rotator spells its own.
float turn_between(const Rot3& a, const Rot3& b);
// "yaw 90" for the log, with pitch and roll added when they aren't 0.
std::string turn_text(const Rot3& rot);

} // namespace gsscoop::core
