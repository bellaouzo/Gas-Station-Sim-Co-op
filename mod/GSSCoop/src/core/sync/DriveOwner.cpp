#include "DriveOwner.h"

#include <cmath>

namespace gsscoop::core
{

bool DriveGate::due(double now, double interval, const DriveSample& s)
{
    const bool changed = !m_sent || std::fabs(s.hold - m_hold) >= k_hold_cm || s.flags != m_flags;
    bool send = false;
    if (changed && now - m_last >= interval)
    {
        m_pose.mark_sent(now, s.pos, s.rot);
        send = true;
    }
    else
    {
        send = m_pose.due(now, interval, s.pos, s.rot);
    }
    if (send)
    {
        m_last = now;
        m_hold = s.hold;
        m_flags = s.flags;
        m_sent = true;
    }
    return send;
}

DriveSend DriveOwner::sample(double now, double interval, bool driving, const DriveSample& s)
{
    if (driving)
    {
        if (m_phase != Phase::Driving)
        {
            m_phase = Phase::Driving;
            m_gate.reset();
        }
        return m_gate.due(now, interval, s) ? DriveSend::Stream : DriveSend::None;
    }
    if (m_phase == Phase::Idle)
    {
        return DriveSend::None;
    }
    if (m_phase == Phase::Driving)
    {
        m_phase = Phase::Rolling;
        m_rest.start(now, s.pos, s.rot);
    }
    if (m_rest.sample(now, s.pos, s.rot))
    {
        m_phase = Phase::Idle;
        return DriveSend::Last;
    }
    return m_gate.due(now, interval, s) ? DriveSend::Stream : DriveSend::None;
}

void DriveOwner::moved(double now, const DriveSample& s)
{
    if (m_phase == Phase::Driving)
    {
        return;
    }
    if (m_phase == Phase::Idle)
    {
        m_gate.reset();
    }
    m_phase = Phase::Rolling;
    m_rest.start(now, s.pos, s.rot);
}

void DriveOwner::cancel()
{
    m_phase = Phase::Idle;
    m_gate.reset();
}

} // namespace gsscoop::core
