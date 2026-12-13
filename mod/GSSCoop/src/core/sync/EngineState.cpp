#include "EngineState.h"

#include "core/protocol/VehicleMessages.h"

namespace gsscoop::core
{

EngineChange EngineState::heard(std::uint8_t flags)
{
    const bool running = (flags & k_drive_seated) != 0;
    // The game turns the boost off on the way out (ReceiveUnpossessed), so a boost without a driver is stale.
    const bool boost = running && (flags & k_drive_boost) != 0;
    return to(running, boost, (flags & k_drive_crashed) != 0);
}

EngineChange EngineState::end()
{
    return to(false, false, false);
}

EngineChange EngineState::to(bool running, bool boost, bool crashed)
{
    EngineChange c;
    c.start = running && !m_running;
    c.stop = !running && m_running;
    c.boost = boost && !m_boost;
    c.unboost = !boost && m_boost;
    c.crash = crashed && !m_crashed;
    c.fix = !crashed && m_crashed;
    m_running = running;
    m_boost = boost;
    m_crashed = crashed;
    return c;
}

} // namespace gsscoop::core
