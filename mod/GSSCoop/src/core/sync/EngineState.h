#pragma once
// How the engine of a vehicle another player drives should look here: running while they sit in it, the
// turbo while they boost, and the overheat crash until it is fixed. Each change is reported once.
#include <cstdint>

namespace gsscoop::core
{

struct EngineChange
{
    bool start{};
    bool stop{};
    bool boost{};
    bool unboost{};
    bool crash{};
    bool fix{};
};

class EngineState
{
  public:
    // The flags of a VehiclePose from the driver.
    EngineChange heard(std::uint8_t flags);
    // Nobody drives it from elsewhere any more: everything that is on goes off.
    EngineChange end();
    bool running() const { return m_running; }
    bool idle() const { return !m_running && !m_boost && !m_crashed; }

  private:
    EngineChange to(bool running, bool boost, bool crashed);

    bool m_running{};
    bool m_boost{};
    bool m_crashed{};
};

} // namespace gsscoop::core
