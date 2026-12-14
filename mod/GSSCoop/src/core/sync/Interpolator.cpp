#include "Interpolator.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

constexpr std::size_t k_max_snapshots = 32;
constexpr double k_offset_drift = 0.002; // how fast the offset may creep up if clocks drift apart

// Without a velocity the last step is carried on for k_coast, held, then given back: senders go
// quiet when a thing stops, so a long silence more likely means it stopped than that packets were lost.
constexpr double k_coast = 0.15;
constexpr double k_coast_hold = 0.3;
constexpr double k_coast_end = 0.6;
constexpr double k_max_step_gap = 0.25; // snapshots further apart say nothing about the speed now
constexpr double k_max_speed = 6000.0;  // cm/s; a faster step is a teleport

constexpr double k_blend_time = 0.15;
constexpr float k_snap_distance = 400.f; // further than this is shown at once
constexpr float k_same_cm = 0.01f;
constexpr float k_same_deg = 0.01f;

constexpr double k_max_extra_delay = 0.1;
constexpr double k_lateness_gain = 0.1;
constexpr double k_lateness_cap = 0.1;
constexpr double k_lateness_scale = 2.5;
constexpr double k_lateness_free = 0.02; // the delay already covers this much
constexpr double k_delay_rise = 0.1;     // seconds of delay per second
constexpr double k_delay_fall = 0.02;

float lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

Vec3 lerp_vec(const Vec3& a, const Vec3& b, float t)
{
    return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.z, b.z, t)};
}

Vec3 sub(const Vec3& a, const Vec3& b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

Vec3 add_scaled(const Vec3& a, const Vec3& b, float scale)
{
    return {a.x + b.x * scale, a.y + b.y * scale, a.z + b.z * scale};
}

float length(const Vec3& v)
{
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

// the short way round from a to b, in (-180, 180]
float angle_delta(float a, float b)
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
    return diff;
}

Rot3 rot_delta(const Rot3& a, const Rot3& b)
{
    return {angle_delta(a.pitch, b.pitch), angle_delta(a.yaw, b.yaw), angle_delta(a.roll, b.roll)};
}

float smoothstep(double t)
{
    const auto f = static_cast<float>(std::clamp(t, 0.0, 1.0));
    return f * f * (3.f - 2.f * f);
}

double speed_between(const PlayerTransform& a, const PlayerTransform& b)
{
    const double span = b.time - a.time;
    return span > 0.0 && span <= k_max_step_gap ? length(sub(b.pose.pos, a.pose.pos)) / span : 0.0;
}

} // namespace

float lerp_angle_deg(float a, float b, float t)
{
    return a + angle_delta(a, b) * t;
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
    const std::optional<Pose> old_track = track(local_time);
    const std::optional<Pose> shown = sample(local_time);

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
    measure_arrival(offset - m_offset, local_time);

    m_snapshots.push_back(snapshot);
    while (m_snapshots.size() > k_max_snapshots)
    {
        m_snapshots.pop_front();
    }
    if (old_track && shown)
    {
        blend_from(*shown, *old_track, local_time);
    }
}

void Interpolator::cut(const PlayerTransform& snapshot, double local_time)
{
    if (!m_has_offset)
    {
        m_offset = local_time - snapshot.time;
        m_has_offset = true;
    }
    const auto older = [&snapshot](const PlayerTransform& t) {
        return static_cast<std::int32_t>(snapshot.seq - t.seq) >= 0;
    };
    while (!m_snapshots.empty() && older(m_snapshots.front()))
    {
        m_snapshots.pop_front();
    }
    if (m_snapshots.empty())
    {
        m_last_seq = snapshot.seq;
    }
    m_snapshots.push_front(snapshot);
    m_blending = false;
}

void Interpolator::measure_arrival(double lateness, double local_time)
{
    m_extra = extra_delay(local_time);
    m_extra_time = local_time;
    m_lateness += (std::clamp(lateness, 0.0, k_lateness_cap) - m_lateness) * k_lateness_gain;
    m_extra_target = std::clamp(m_lateness * k_lateness_scale - k_lateness_free, 0.0, k_max_extra_delay);
}

double Interpolator::extra_delay(double local_time) const
{
    const double dt = std::max(local_time - m_extra_time, 0.0);
    return m_extra_target > m_extra ? std::min(m_extra_target, m_extra + k_delay_rise * dt)
                                    : std::max(m_extra_target, m_extra - k_delay_fall * dt);
}

double Interpolator::delay_at(double local_time) const
{
    return m_delay + extra_delay(local_time);
}

void Interpolator::blend_from(const Pose& shown, const Pose& old_track, double local_time)
{
    const Pose now_track = track(local_time).value_or(old_track);
    const Rot3 turned = rot_delta(old_track.rot, now_track.rot);
    const bool same = length(sub(now_track.pos, old_track.pos)) <= k_same_cm &&
                      std::max({std::abs(turned.pitch), std::abs(turned.yaw), std::abs(turned.roll)}) <= k_same_deg;
    if (same)
    {
        return;
    }
    m_blend_pos = sub(shown.pos, now_track.pos);
    m_blend_rot = rot_delta(now_track.rot, shown.rot);
    m_blend_start = local_time;
    m_blending = length(m_blend_pos) <= k_snap_distance;
}

std::optional<Pose> Interpolator::sample(double local_time) const
{
    std::optional<Pose> pose = track(local_time);
    if (!pose || !m_blending || local_time - m_blend_start >= k_blend_time)
    {
        return pose;
    }
    const float left = 1.f - smoothstep((local_time - m_blend_start) / k_blend_time);
    pose->pos = add_scaled(pose->pos, m_blend_pos, left);
    pose->rot = {pose->rot.pitch + m_blend_rot.pitch * left, pose->rot.yaw + m_blend_rot.yaw * left,
                 pose->rot.roll + m_blend_rot.roll * left};
    return pose;
}

std::optional<Pose> Interpolator::track(double local_time) const
{
    if (m_snapshots.empty())
    {
        return std::nullopt;
    }
    const double render_time = local_time - m_offset - delay_at(local_time); // in sender clock

    if (render_time <= m_snapshots.front().time)
    {
        return m_snapshots.front().pose;
    }
    if (render_time > m_snapshots.back().time)
    {
        return past_newest(render_time - m_snapshots.back().time);
    }
    std::size_t i = m_snapshots.size() - 1;
    while (i > 1 && render_time <= m_snapshots[i - 1].time)
    {
        --i;
    }
    const auto& a = m_snapshots[i - 1];
    const auto& b = m_snapshots[i];
    const double span = b.time - a.time;
    const float t = span > 0.0 ? static_cast<float>(std::clamp((render_time - a.time) / span, 0.0, 1.0)) : 1.0f;
    return lerp_pose(a.pose, b.pose, t);
}

Pose Interpolator::past_newest(double ahead) const
{
    const std::size_t count = m_snapshots.size();
    const auto& last = m_snapshots.back();
    Pose p = last.pose;
    if (p.vel.x != 0.f || p.vel.y != 0.f || p.vel.z != 0.f)
    {
        p.pos = add_scaled(p.pos, p.vel, static_cast<float>(std::min(ahead, m_max_extrapolation)));
        return p;
    }
    if (count < 2)
    {
        return p;
    }
    const auto& prev = m_snapshots[count - 2];
    const double speed = speed_between(prev, last);
    if (speed <= 0.0 || speed > k_max_speed)
    {
        return p;
    }
    double lead = std::min({ahead, k_coast, m_max_extrapolation});
    // A thing that was slowing keeps slowing, so one that just stopped barely overshoots.
    const double before = count >= 3 ? speed_between(m_snapshots[count - 3], prev) : 0.0;
    if (before > speed)
    {
        const double slowing = (before - speed) / (speed * (last.time - prev.time));
        lead = lead < 1.0 / slowing ? lead - 0.5 * slowing * lead * lead : 0.5 / slowing;
    }
    lead *= std::clamp((k_coast_end - ahead) / (k_coast_end - k_coast_hold), 0.0, 1.0);
    p.pos = add_scaled(p.pos, sub(last.pose.pos, prev.pose.pos), static_cast<float>(lead / (last.time - prev.time)));
    return p;
}

std::optional<Pose> Interpolator::newest() const
{
    return m_snapshots.empty() ? std::nullopt : std::optional<Pose>(m_snapshots.back().pose);
}

} // namespace gsscoop::core
