#pragma once
// Client: the car lift's screens and the garage HUD for a host job (docs/systems/garage.md). The lift's
// screens show the car's broken parts while it is up; the game only updates them from the lift's own job,
// which runs on the host. When the host's lift comes down the job is over, so the HUD's job view closes.
// Game thread only.
#include "core/Types.h"

#include <map>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>

namespace gsscoop::core
{
class GarageClient;
}

namespace gsscoop::game
{

class CustomerShare;
class EntityRegistry;

class LiftScreens
{
  public:
    void update(const EntityRegistry& entities, const core::GarageClient& cars, const CustomerShare& customers);
    void clear() { m_lifts.clear(); }

  private:
    struct Lift
    {
        bool up{};
        int shown{-1}; // what this lift's screens were last set to here, -1 if never
        RC::Unreal::FWeakObjectPtr car;
    };

    std::map<core::NetId, Lift> m_lifts;
};

} // namespace gsscoop::game
