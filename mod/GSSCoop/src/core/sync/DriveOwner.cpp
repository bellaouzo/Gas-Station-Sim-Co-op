#include "DriveOwner.h"

#include <cmath>

namespace gsscoop::core
{

bool DriveGate::due(double now, double interval, const DriveSample& s)
{
    const bool changed = !m_sent || std::fabs(s.hold - m_hold) >= k_hold_step ||
                         std::fabs(s.target_hold - m_target_hold) >= k_hold_step ||
                         std::fabs(s.steer - m_steer) >= k_steer_step || std::fabs(s.heat - m_heat) >= k_heat_step ||
                         s.flags != m_flags;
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
        m_target_hold = s.target_hold;
        m_steer = s.steer;
        m_heat = s.heat;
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
            m_gate.due(now, interval, s);
            return DriveSend::Seat;
        }
        return m_gate.due(now, interval, s) ? DriveSend::Stream : DriveSend::None;
    }
    if (m_phase == Phase::Idle)
    {
        return DriveSend::None;
    }
    if (m_phase == Phase::Driving)
    {
        // Sent at once, not after the interval: the others take the driver out of the seat on this pose.
        m_phase = Phase::Rolling;
        m_rest.start(now, s.pos, s.rot);
        m_gate.reset();
        m_gate.due(now, interval, s);
        return DriveSend::Seat;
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

bool DriverSeats::heard(NetId vehicle, PlayerId from, bool seated)
{
    Stream& s = m_streams[vehicle];
    const bool changed = s.player != from || s.seated != seated;
    s = Stream{from, seated};
    return changed;
}

PlayerId DriverSeats::driver(NetId vehicle, PlayerId lock_holder) const
{
    const auto it = m_streams.find(vehicle);
    const Stream* s = it != m_streams.end() ? &it->second : nullptr;
    if (lock_holder != k_no_player)
    {
        return s && s->player == lock_holder && !s->seated ? k_no_player : lock_holder;
    }
    return s && s->seated ? s->player : k_no_player;
}

void DriverSeats::drop_player(PlayerId id)
{
    std::erase_if(m_streams, [id](const auto& entry) { return entry.second.player == id; });
}

} // namespace gsscoop::core
