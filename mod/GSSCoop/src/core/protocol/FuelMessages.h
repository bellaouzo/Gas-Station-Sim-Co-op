#pragma once
// The station fuel tanks (docs/systems/fuel.md); part of the Message variant in Protocol.h.
#include "Checks.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <tuple>

namespace gsscoop::core
{

// EFuelMagazine: GAS_STATION = 0, AIRPORT = 1
inline constexpr std::uint8_t k_fuel_magazine_count = 2;

inline bool plausible_tank_delta(float delta)
{
    return std::isfinite(delta) && std::fabs(delta) >= 0.01f && std::fabs(delta) <= k_max_litres;
}

// The host's tank. Sent when it changes (at most twice a second) and to a player who joins.
struct TankLevelMsg
{
    static constexpr MsgType k_type = MsgType::TankLevel;
    std::uint8_t magazine{};
    float level{};
    float capacity{};

    static constexpr auto k_fields = std::tuple{&TankLevelMsg::magazine, &TankLevelMsg::level, &TankLevelMsg::capacity};
    bool valid() const
    {
        return magazine < k_fuel_magazine_count && plausible_litres(level) && plausible_litres(capacity);
    }
};

// Fuel a client's own game added to or took from its tank since the last report.
struct TankDeltaMsg
{
    static constexpr MsgType k_type = MsgType::TankDelta;
    std::uint8_t magazine{};
    float delta{};

    static constexpr auto k_fields = std::tuple{&TankDeltaMsg::magazine, &TankDeltaMsg::delta};
    bool valid() const { return magazine < k_fuel_magazine_count && plausible_tank_delta(delta); }
};

// Fuel a client ordered, taken out of its own pending fuel; the host's tanker brings it.
struct FuelOrderMsg
{
    static constexpr MsgType k_type = MsgType::FuelOrder;
    std::uint8_t magazine{};
    float litres{};

    static constexpr auto k_fields = std::tuple{&FuelOrderMsg::magazine, &FuelOrderMsg::litres};
    bool valid() const { return magazine < k_fuel_magazine_count && plausible_tank_delta(litres) && litres > 0.f; }
};

} // namespace gsscoop::core
