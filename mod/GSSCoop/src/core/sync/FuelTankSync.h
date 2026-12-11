#pragma once
// The station fuel tank (docs/systems/fuel.md, "Implemented: shared fuel tank"). The host owns the level;
// every machine polls its own, clients report what their game changed and copy the host's level.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/FuelMessages.h"

#include <optional>
#include <span>
#include <utility>

namespace gsscoop::core
{

inline constexpr ActionId k_action_fuel_valve = 14;

// Spots changes the game made to the tank by comparing each reading with the last known level.
class FuelTankSync
{
  public:
    static constexpr float k_epsilon = 0.01f;

    // The first reading only sets the baseline.
    std::optional<float> observe(float level);
    // After the mod changed the tank itself, so that change isn't reported as a local one.
    void set_known(float level) { m_known = level; }
    std::optional<float> known() const { return m_known; }
    // client: the host's level arrived. Returns what this tank should hold now: the host's level plus what
    // the game changed here since the last report. That part stays unreported, so the next observe() sends
    // it; answering every level with a delta at once never ends while a pump drains the tank.
    float follow(float host_level, float local_level);
    // A different tank object (a new pawn after a load): its first reading is a new baseline.
    void rebase() { m_known.reset(); }
    void reset()
    {
        m_known.reset();
        m_held.reset();
    }

    // client: the host's level arrived while the tank couldn't be read; the latest is applied later
    void hold(const TankLevelMsg& level) { m_held = level; }
    std::optional<TankLevelMsg> take_held() { return std::exchange(m_held, std::nullopt); }

  private:
    std::optional<float> m_known;
    std::optional<TankLevelMsg> m_held;
};

// The level a client's delta asks for, kept between empty and the capacity (no upper bound without one).
float tank_target(float level, float delta, float capacity);

// The most the host pays for a client's fill of spent litres at its own price per litre. The game's own
// formula is native and untraced, so this only stops a payout far beyond the fuel's price.
float fuel_pay_limit(float spent, float price);

// A client turned the tank valve. The wheel is a child actor, so it is named by where it stands.
struct FuelValveArgs
{
    Vec3 pos;
};

Bytes encode_fuel_valve(const FuelValveArgs& args);
std::optional<FuelValveArgs> decode_fuel_valve(std::span<const std::uint8_t> data);

} // namespace gsscoop::core
