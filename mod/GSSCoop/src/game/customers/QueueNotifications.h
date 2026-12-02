#pragma once
// The HUD's "Customer at [CASH REGISTER] xN" / "Customer at [FUEL] xN" lines count the host's customers
// on every machine. A client's own queues only hold the customer being served there, and the host's count
// misses customers a client checked out. Game thread only.
#include "core/sync/CustomerTasks.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <cstdint>
#include <set>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class QueueNotifications
{
  public:
    void tick(const core::CustomerTasks& tasks, double now);
    void stop();

  private:
    RC::Unreal::UObject* manager(double now);
    void show(RC::Unreal::UObject* manager, std::uint8_t type, std::int32_t amount);

    RC::Unreal::FWeakObjectPtr m_manager;
    double m_next_tick{};
    double m_next_search{};
    std::set<std::uint8_t> m_logged;
};

} // namespace gsscoop::game
