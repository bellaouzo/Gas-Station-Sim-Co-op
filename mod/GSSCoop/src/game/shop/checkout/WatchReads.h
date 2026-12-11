#pragma once
// What the local player's register minigame and fill-up show right now, for CheckoutWatch.
// Game thread only.
#include "core/sync/CheckoutFeed.h"

#include <optional>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry;

namespace watch
{

// The register fields read here; false (one logged line) if any doesn't match.
bool check_layout();

// The register whose minigame runs on this machine, with every product on its counter.
std::optional<core::RegisterReading> read_register(const EntityRegistry& entities);

// Where the station's own worker stands (its EmployeeeWayPoint arrow), if it has one.
std::optional<core::Vec3> worker_spot(RC::Unreal::UObject* station);

// The local player's fuel minigame at a registered pump.
class FillReader
{
  public:
    std::optional<core::FuelFeed::Fill> read(const EntityRegistry& entities, RC::Unreal::UObject* pawn, double now);
    void clear() { m_fill = RC::Unreal::FWeakObjectPtr(); }

  private:
    RC::Unreal::FWeakObjectPtr m_fill;
    double m_search_at{};
};

} // namespace watch
} // namespace gsscoop::game
