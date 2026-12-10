#include "SettleBlend.h"

#include "core/sync/Interpolator.h"
#include "core/sync/ItemMotion.h"

#include <cmath>

namespace gsscoop::core
{
namespace
{

float distance(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

float smoothstep(double t)
{
    const auto f = static_cast<float>(t);
    return f * f * (3.f - 2.f * f);
}

} // namespace

Pose SettleBlend::apply(const Pose& sampled, const Pose& newest, double now)
{
    m_started_jump = 0.f;
    if (!m_has)
    {
        m_has = true;
        m_out = m_last = sampled;
        m_still_since = now;
        return sampled;
    }
    // A held pose comes back exactly the same, so any change at all is movement.
    const bool moved = pose_moved(sampled.pos, sampled.rot, m_last.pos, m_last.rot, 0.01f, 0.01f);
    m_last = sampled;
    // The newest pose, not the sampled one: the interpolator may show only the start of the jump yet.
    if (moved && !m_blending && now - m_still_since >= k_still_for)
    {
        const float jump = distance(m_out.pos, newest.pos);
        if (jump <= k_max_jump_cm &&
            pose_moved(m_out.pos, m_out.rot, newest.pos, newest.rot, k_min_jump_cm, k_min_jump_deg))
        {
            m_blending = true;
            m_from = m_out;
            m_blend_start = now;
            m_started_jump = jump;
        }
    }
    if (moved)
    {
        m_still_since = now;
    }
    if (m_blending)
    {
        const double t = (now - m_blend_start) / k_blend_time;
        if (t < 1.0)
        {
            m_out = lerp_pose(m_from, sampled, smoothstep(t));
            return m_out;
        }
        m_blending = false;
    }
    m_out = sampled;
    return m_out;
}

} // namespace gsscoop::core
