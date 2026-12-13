#include "WheelSpin.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

constexpr float k_pull = 8.f;   // how fast the shown spin closes on the predicted one, per second
constexpr float k_steer = 12.f; // the same for steering

float wrap(float a)
{
    const float w = std::fmod(a + 180.f, 360.f);
    return (w < 0.f ? w + 360.f : w) - 180.f;
}

} // namespace

float turn_between(float a, float b)
{
    return wrap(a - b);
}

void WheelSpin::push(double time, double now, const std::vector<WheelAngle>& wheels)
{
    if (m_target.empty() || wheels.size() != m_target.size())
    {
        m_target = wheels;
        m_rate.assign(wheels.size(), 0.f);
        m_shown = wheels;
        for (WheelAngle& w : m_shown)
        {
            w.spin = wrap(w.spin);
        }
        m_sent = time;
        m_heard = now;
        m_shown_at = now;
        return;
    }
    const double gap = time - m_sent;
    if (gap <= 0.0)
    {
        return;
    }
    for (std::size_t i = 0; i < wheels.size(); ++i)
    {
        m_rate[i] = gap <= k_max_gap ? static_cast<float>(turn_between(wheels[i].spin, m_target[i].spin) / gap) : 0.f;
    }
    m_target = wheels;
    m_sent = time;
    m_heard = now;
}

const std::vector<WheelAngle>& WheelSpin::advance(double now)
{
    const float dt = static_cast<float>(std::clamp(now - m_shown_at, 0.0, 0.1));
    m_shown_at = now;
    const double since = now - m_heard;
    const bool coasting = since <= k_coast;
    const float ahead = static_cast<float>(std::clamp(since, 0.0, k_coast));
    const float pull = std::min(1.f, k_pull * dt);
    const float ease = std::min(1.f, k_steer * dt);
    for (std::size_t i = 0; i < m_shown.size(); ++i)
    {
        const float predicted = m_target[i].spin + m_rate[i] * ahead;
        float spin = m_shown[i].spin + (coasting ? m_rate[i] * dt : 0.f);
        spin += turn_between(predicted, spin) * pull;
        m_shown[i].spin = wrap(spin);
        m_shown[i].steer += (m_target[i].steer - m_shown[i].steer) * ease;
    }
    return m_shown;
}

} // namespace gsscoop::core
