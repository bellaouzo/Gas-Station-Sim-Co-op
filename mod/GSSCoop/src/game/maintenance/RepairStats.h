#pragma once
// Host: the personal stats a finished garage job adds (CARS_REPAIRED) go to the players who fixed its parts
// (docs/systems/stats.md). Game thread only.
#include "core/CallDepth.h"
#include "core/sync/GarageCredits.h"
#include "core/Types.h"
#include "game/economy/StatCredit.h"

#include <cstddef>
#include <optional>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class CustomerShare;
class HookRegistry;

class RepairStats
{
  public:
    explicit RepairStats(CustomerShare& customers) : m_customers(customers) {}

    void install(HookRegistry& hooks);
    void start(bool host);
    void stop();
    void tick();

    // Host: a client's fix of `part`, before the host makes it.
    void fixed(core::NetId car, std::size_t part, core::PlayerId by) { m_credits.fixed(car, part, by); }
    void forget(core::NetId car) { m_credits.forget(car); }
    void drop_player(core::PlayerId player) { m_credits.drop_player(player); }

  private:
    void before_finish(RC::Unreal::UObject* lift);
    void after_finish();
    void close();

    CustomerShare& m_customers;
    core::GarageCredits m_credits;
    std::optional<StatCreditScope> m_scope;
    core::NetId m_finishing{core::k_no_entity};
    core::CallDepth m_depth;
    bool m_host{};
};

} // namespace gsscoop::game
