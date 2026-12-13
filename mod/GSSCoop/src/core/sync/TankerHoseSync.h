#pragma once
// The fuel tanker's hose and pour sound (docs/systems/fuel.md). The host tracks what clients were told;
// clients keep the host's tanker states. A pour is seen from the tanker's own fuel going down.
#include "core/protocol/FuelMessages.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace gsscoop::core
{

// TankerHoseMsg without the tanker id.
struct HoseState
{
    std::uint8_t flags{};
    std::string target;
    Vec3 target_pos;
    std::string sound;
    Vec3 sound_pos;
};

bool same_hose(const HoseState& a, const HoseState& b);
TankerHoseMsg hose_msg(NetId tanker, const HoseState& state);
HoseState hose_state(const TankerHoseMsg& msg);
// The driver's task shows the "Fuel delivery" notification and the objective marker on the valve wheel
// only while its nozzle is in the station tank and the valve has to be turned by hand.
bool waits_for_valve(const HoseState& state, bool automatic_valve);

class HoseHost
{
  public:
    // The message to broadcast when the tanker differs from what clients last got.
    std::optional<TankerHoseMsg> observe(NetId tanker, const HoseState& state);
    // Every known tanker missing from `live` is gone; returns the messages saying so.
    std::vector<TankerHoseMsg> drop_missing(const std::set<NetId>& live);
    std::vector<TankerHoseMsg> snapshot() const;
    std::size_t size() const { return m_sent.size(); }
    void clear() { m_sent.clear(); }

  private:
    std::map<NetId, HoseState> m_sent;
};

class HoseClient
{
  public:
    void on_msg(const TankerHoseMsg& msg);
    const HoseState* find(NetId tanker) const;
    const std::map<NetId, HoseState>& tankers() const { return m_tankers; }
    void clear() { m_tankers.clear(); }

  private:
    std::map<NetId, HoseState> m_tankers;
};

// Pouring while the tanker's fuel keeps going down. The pour takes fuel every frame, so a level that
// stays put for longer than the hold time means it stopped.
class PourWatch
{
  public:
    static constexpr double k_hold = 0.75; // seconds

    bool feed(float litres, double now);
    bool pouring() const { return m_pouring; }

  private:
    std::optional<float> m_last;
    double m_last_drop{-1.0};
    bool m_pouring{};
};

} // namespace gsscoop::core
