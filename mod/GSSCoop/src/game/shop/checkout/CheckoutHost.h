#pragma once
// Host side of the remote checkout: sends the basket a customer puts on the counter, and pays and
// finishes that customer when a client's checkout of it ends. Game thread only.
#include "core/protocol/Protocol.h"
#include "core/session/Session.h"

#include <map>
#include <set>
#include <vector>

namespace gsscoop::game
{

class CustomerShare;
class EntityRegistry;

class CheckoutHost
{
  public:
    void start(EntityRegistry& entities, CustomerShare& customers);
    void detach();

    void tick(double now, std::vector<core::Message>& out);
    void on_join(core::Session& session, core::PlayerId id) const;
    void on_result(core::PlayerId from, const core::CheckoutResultMsg& result);

  private:
    void poll_registers(double now, std::vector<core::Message>& out);

    std::map<core::NetId, core::CheckoutBasketMsg> m_sent;  // last basket per register
    std::map<core::NetId, double> m_waiting_since;          // when a customer became next in line
    std::set<core::NetId> m_served;                         // customers a client checked out
    double m_next_poll{};
    EntityRegistry* m_entities{};
    CustomerShare* m_customers{};
    bool m_running{};
};

} // namespace gsscoop::game
