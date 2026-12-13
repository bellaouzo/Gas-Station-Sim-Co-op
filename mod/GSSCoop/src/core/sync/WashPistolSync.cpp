#include "WashPistolSync.h"

namespace gsscoop::core
{

PistolChange PistolLooks::apply(NetId station, const PistolLook& want)
{
    auto [it, fresh] = m_shown.try_emplace(station, want);
    if (fresh)
    {
        // This machine's copy may still have any nozzle on it.
        return PistolChange{true, want.firing, false};
    }
    const PistolLook was = it->second;
    it->second = want;
    return PistolChange{want.nozzle != was.nozzle, want.firing && !was.firing, !want.firing && was.firing};
}

bool PistolLooks::forget(NetId station)
{
    auto it = m_shown.find(station);
    if (it == m_shown.end())
    {
        return false;
    }
    const bool firing = it->second.firing;
    m_shown.erase(it);
    return firing;
}

bool PistolLooks::firing(NetId station) const
{
    auto it = m_shown.find(station);
    return it != m_shown.end() && it->second.firing;
}

void PistolLooks::clear()
{
    m_shown.clear();
}

PistolSend PistolStream::read(NetId station, const PistolLook& look, const Vec3& pos, const Rot3& rot, double now,
                              double interval)
{
    auto [it, fresh] = m_mine.try_emplace(station);
    Mine& mine = it->second;
    if (fresh || mine.look != look)
    {
        mine.look = look;
        mine.gate.mark_sent(now, pos, rot);
        return PistolSend::Change;
    }
    return mine.gate.due(now, interval, pos, rot) ? PistolSend::Pose : PistolSend::None;
}

bool PistolStream::drop(NetId station)
{
    return m_mine.erase(station) > 0;
}

} // namespace gsscoop::core
