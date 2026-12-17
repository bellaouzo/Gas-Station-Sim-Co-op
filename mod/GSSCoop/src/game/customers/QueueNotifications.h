#pragma once
// The HUD's "Customer at [CASH REGISTER] xN" / "Customer at [FUEL] xN" lines count the host's customers
// on every machine. A client's own queues only hold the customer being served there, and the host's count
// misses customers a client checked out. Game thread only.
#include "core/Every.h"
#include "core/sync/CustomerTasks.h"
#include "game/engine/CachedObject.h"
#include "game/SyncSystem.h"
#include "platform/Config.h"

#include <cstdint>
#include <map>
#include <set>
#include <string_view>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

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
    QueueNotifications(const platform::Config& config, const CustomerShare& customers);

    void tick(SyncContext& ctx) override;
    void stop() override;

  private:
    static constexpr std::uint64_t k_never = ~std::uint64_t{0};

    // Car lifts or wash stations here, found again every few seconds.
    struct Holders
    {
        const wchar_t* class_name{};
        RC::Unreal::UObject* (*car)(RC::Unreal::UObject*){};
        std::vector<RC::Unreal::FWeakObjectPtr> found;
        core::Every search{5.0};

        std::vector<RC::Unreal::UObject*> live(double now);
    };

    // services: also the car wash and garage lines, which the host's game keeps itself
    void count(const core::CustomerTasks& tasks, double now, bool services);
    // Host customers with this task whose replica car is on one of the holders.
    std::int32_t parked(const core::CustomerTasks& tasks, std::string_view task, Holders& holders, double now) const;
    RC::Unreal::UObject* manager(double now);
    void show(RC::Unreal::UObject* manager, std::uint8_t type, std::int32_t amount);

    const platform::Config& m_config;
    const CustomerShare& m_customers;
    CachedObject m_manager;
    // The lines are counted when a task changes, and now and then for what no task says (a car on a lift).
    core::Every m_tick{0.5};
    std::uint64_t m_counted{k_never};
    Holders m_lifts;
    Holders m_stations;
    std::set<std::uint8_t> m_logged;
    std::map<std::uint8_t, std::int32_t> m_set; // the amount each line was last given
    std::set<std::uint8_t> m_stuck;             // lines whose amount didn't change when set
    std::set<std::uint8_t> m_moved;             // lines the game changed after they were set
};

} // namespace gsscoop::game
