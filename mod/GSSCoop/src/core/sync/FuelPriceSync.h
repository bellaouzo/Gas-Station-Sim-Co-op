#pragma once
// A client's fuel price change (docs/systems/fuel.md, "Implemented: fuel price"). The client's board doesn't
// apply it; the host's board does, and the new price reaches everyone the way the host's own changes do.
#include "core/protocol/ActionMessages.h"

#include <optional>
#include <span>

namespace gsscoop::core
{

inline constexpr ActionId k_action_fuel_price = 13;

inline constexpr std::uint8_t k_fuel_type_count = 2; // EFuelMagazine: gas station, airport
inline constexpr float k_max_fuel_price = 100.f;     // far above the game's own limit; the game clamps

struct FuelPriceArgs
{
    std::uint8_t fuel_type{};
    bool reset{};  // back to the game's default price; price is unused
    float price{}; // the new price per unit
};

Bytes encode_fuel_price(const FuelPriceArgs& args);
// Rejects an unknown fuel type and a price that isn't a positive number below k_max_fuel_price.
std::optional<FuelPriceArgs> decode_fuel_price(std::span<const std::uint8_t> data);

} // namespace gsscoop::core
