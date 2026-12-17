#include "ItemMotion.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

float angle_diff(float a, float b)
{
    const float d = std::fmod(std::abs(a - b), 360.f);
    return d > 180.f ? 360.f - d : d;
}

} // namespace

bool pose_moved(const Vec3& a_pos, const Rot3& a_rot, const Vec3& b_pos, const Rot3& b_rot, float cm, float deg)
{
    const float dx = a_pos.x - b_pos.x;
    const float dy = a_pos.y - b_pos.y;
    const float dz = a_pos.z - b_pos.z;
    if (dx * dx + dy * dy + dz * dz > cm * cm)
    {
        return true;
    }
    const float turn = std::max(
        {angle_diff(a_rot.pitch, b_rot.pitch), angle_diff(a_rot.yaw, b_rot.yaw), angle_diff(a_rot.roll, b_rot.roll)});
    return turn > deg;
}

void RestDetector::start(double now, const Vec3& pos, const Rot3& rot)
{
    m_started = now;
    m_still_since = now;
    m_pos = pos;
    m_rot = rot;
}

bool RestDetector::sample(double now, const Vec3& pos, const Rot3& rot)
{
    if (pose_moved(pos, rot, m_pos, m_rot, k_still_cm, k_still_deg))
    {
        m_still_since = now;
        m_pos = pos;
        m_rot = rot;
    }
    return now - m_still_since >= k_still_for || now - m_started >= k_give_up;
}

bool PoseGate::due(double now, double interval, const Vec3& pos, const Rot3& rot)
{
    if (m_sent && now - m_last < interval)
    {
        return false;
    }
    const bool changed = !m_sent || pose_moved(pos, rot, m_pos, m_rot, 0.1f, 0.2f);
    if (!changed && now - m_last < k_keepalive)
    {
        return false;
    }
    mark_sent(now, pos, rot);
    return true;
}

void PoseGate::mark_sent(double now, const Vec3& pos, const Rot3& rot)
{
    m_sent = true;
    m_last = now;
    m_pos = pos;
    m_rot = rot;
}

bool FlagPoseGate::due(double now, const Vec3& pos, const Rot3& rot, std::uint8_t flags)
{
    if (!m_gate.due(now, 0.0, pos, rot))
    {
        if (flags == m_flags && m_repeats == 0)
        {
            return false;
        }
        m_gate.mark_sent(now, pos, rot);
    }
    note(flags);
    return true;
}

void FlagPoseGate::mark_sent(double now, const Vec3& pos, const Rot3& rot, std::uint8_t flags)
{
    m_gate.mark_sent(now, pos, rot);
    note(flags);
}

void FlagPoseGate::note(std::uint8_t flags)
{
    if (flags != m_flags)
    {
        m_repeats = k_repeats;
    }
    else if (m_repeats > 0)
    {
        --m_repeats;
    }
    m_flags = flags;
}
void StreamWatch::heard(double now)
{
    m_heard = now;
    m_quiet = false;
}

bool StreamWatch::went_quiet(double now)
{
    if (m_quiet || now - m_heard < k_silence)
    {
        return false;
    }
    m_quiet = true;
    return true;
}

} // namespace gsscoop::core
