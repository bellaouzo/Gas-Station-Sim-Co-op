#pragma once
// The HUD's "Customer at [CASH REGISTER] xN" / "Customer at [FUEL] xN" lines count the host's customers
// on every machine. A client's own queues only hold the customer being served there, and the host's count
// misses customers a client checked out. Game thread only.
#include "core/sync/CustomerTasks.h"
#include "game/SyncSystem.h"
#include "platform/Config.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <cstdint>
#include <set>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class CustomerShare;

class QueueNotifications final : public SyncSystem
{
  public:
    QueueNotifications(const platform::Config& config, const CustomerShare& customers)
        : m_config(config), m_customers(customers)
    {
    }

    void tick(SyncContext& ctx) override;
    void stop() override;

  private:
    void count(const core::CustomerTasks& tasks, double now);
    RC::Unreal::UObject* manager(double now);
    void show(RC::Unreal::UObject* manager, std::uint8_t type, std::int32_t amount);

    const platform::Config& m_config;
    const CustomerShare& m_customers;
    RC::Unreal::FWeakObjectPtr m_manager;
    double m_next_tick{};
    double m_next_search{};
    std::set<std::uint8_t> m_logged;
};

} // namespace gsscoop::game
