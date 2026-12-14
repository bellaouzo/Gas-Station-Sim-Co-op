#pragma once
// The local station fuel tank: the fuel fields of the local player character's ItemInventory, the same
// component as the wallet and the warehouse (docs/systems/fuel.md). Game thread only.
#include "game/engine/CachedObject.h"

#include <optional>
#include <string_view>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class FuelTank
{
  public:
    struct Reading
    {
        float level{};
        float capacity{};
    };

    // The fields the tank reads and writes; false and one error line if the game's differ.
    static bool check_layout(std::string_view system);

    std::optional<Reading> read(double now);
    // Through AddFuel, which keeps the tank within its capacity and updates the fuel state and gauges.
    bool add(float litres, double now);
    bool set_capacity(float capacity, double now);
    // True once after the tank object changed (a new pawn), so the caller can drop its baseline.
    bool take_changed();
    void forget();

  private:
    RC::Unreal::UObject* inventory(double now);

    CachedObject m_inventory;
    bool m_changed{};
    bool m_logged{};
    bool m_read_warned{};
    bool m_write_warned{};
};

} // namespace gsscoop::game
