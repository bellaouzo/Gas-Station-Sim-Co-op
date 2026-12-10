#include "Interpolator.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

constexpr std::size_t k_max_snapshots = 32;
constexpr double k_offset_drift = 0.002; // how fast the offset may creep up if clocks drift apart

float lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

Vec3 lerp_vec(const Vec3& a, const Vec3& b, float t)
{
    return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.z, b.z, t)};
}

} // namespace

float lerp_angle_deg(float a, float b, float t)
{
    float diff = std::fmod(b - a, 360.0f);
    if (diff > 180.0f)
    {
        diff -= 360.0f;
    }
    else if (diff < -180.0f)
    {
        diff += 360.0f;
    }
    return a + diff * t;
}

Pose lerp_pose(const Pose& a, const Pose& b, float t)
{
    Pose p;
    p.pos = lerp_vec(a.pos, b.pos, t);
    p.vel = lerp_vec(a.vel, b.vel, t);
    p.rot = {lerp_angle_deg(a.rot.pitch, b.rot.pitch, t), lerp_angle_deg(a.rot.yaw, b.rot.yaw, t),
             lerp_angle_deg(a.rot.roll, b.rot.roll, t)};
    return p;
}

Interpolator::Interpolator(double delay, double max_extrapolation)
    : m_delay(delay), m_max_extrapolation(max_extrapolation)
{
}

void Interpolator::push(const PlayerTransform& snapshot, double local_time)
{
    const bool newer = m_snapshots.empty() || static_cast<std::int32_t>(snapshot.seq - m_last_seq) > 0;
    if (!newer)
    {
        return;
    }
    m_last_seq = snapshot.seq;

    const double offset = local_time - snapshot.time;
    if (!m_has_offset || offset < m_offset)
    {
        m_offset = offset;
        m_has_offset = true;
    }
    else
    {
        m_offset += (offset - m_offset) * k_offset_drift;
    }

    m_snapshots.push_back(snapshot);
    while (m_snapshots.size() > k_max_snapshots)
    {
        m_snapshots.pop_front();
    }
}

std::optional<Pose> Interpolator::sample(double local_time) const
{
    if (m_snapshots.empty())
    {
        return std::nullopt;
    }
    const double render_time = local_time - m_offset - m_delay; // in sender clock

    const auto& first = m_snapshots.front();
    if (render_time <= first.time)
    {
        return first.pose;
    }
    for (std::size_t i = 1; i < m_snapshots.size(); ++i)
    {
        const auto& a = m_snapshots[i - 1];
        const auto& b = m_snapshots[i];
        if (render_time <= b.time)
        {
            const double span = b.time - a.time;
            const float t = span > 0.0 ? static_cast<float>((render_time - a.time) / span) : 1.0f;
            return lerp_pose(a.pose, b.pose, t);
        }
    }

    // Past the newest snapshot: extrapolate along its velocity for a short while, then hold.
    const auto& last = m_snapshots.back();
    const float dt = static_cast<float>(std::min(render_time - last.time, m_max_extrapolation));
    Pose p = last.pose;
    p.pos = {p.pos.x + p.vel.x * dt, p.pos.y + p.vel.y * dt, p.pos.z + p.vel.z * dt};
    return p;
}

std::optional<Pose> Interpolator::newest() const
{
    return m_snapshots.empty() ? std::nullopt : std::optional<Pose>(m_snapshots.back().pose);
}

} // namespace gsscoop::core
