#include "Rotation.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace gsscoop::core
{
namespace
{

constexpr double k_half_rad = 3.14159265358979323846 / 360.0;
constexpr double k_deg = 180.0 / 3.14159265358979323846;

} // namespace

Quat quat_of(const Rot3& rot)
{
    const double p = std::fmod(static_cast<double>(rot.pitch), 360.0) * k_half_rad;
    const double y = std::fmod(static_cast<double>(rot.yaw), 360.0) * k_half_rad;
    const double r = std::fmod(static_cast<double>(rot.roll), 360.0) * k_half_rad;
    const double sp = std::sin(p), cp = std::cos(p);
    const double sy = std::sin(y), cy = std::cos(y);
    const double sr = std::sin(r), cr = std::cos(r);
    return Quat{static_cast<float>(cr * sp * sy - sr * cp * cy), static_cast<float>(-cr * sp * cy - sr * cp * sy),
                static_cast<float>(cr * cp * sy - sr * sp * cy), static_cast<float>(cr * cp * cy + sr * sp * sy)};
}

float turn_between(const Rot3& a, const Rot3& b)
{
    const Quat qa = quat_of(a);
    const Quat qb = quat_of(b);
    const double dot = static_cast<double>(qa.x) * qb.x + static_cast<double>(qa.y) * qb.y +
                       static_cast<double>(qa.z) * qb.z + static_cast<double>(qa.w) * qb.w;
    return static_cast<float>(2.0 * std::acos(std::min(1.0, std::abs(dot))) * k_deg);
}

std::string turn_text(const Rot3& rot)
{
    std::string out = std::format("yaw {:.0f}", rot.yaw);
    if (std::abs(rot.pitch) >= 0.5f)
    {
        out += std::format(", pitch {:.0f}", rot.pitch);
    }
    if (std::abs(rot.roll) >= 0.5f)
    {
        out += std::format(", roll {:.0f}", rot.roll);
    }
    return out;
}

} // namespace gsscoop::core
