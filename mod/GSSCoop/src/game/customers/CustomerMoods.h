#pragma once
// The happy or angry face over the host's customers, on the clients' replicas (docs/systems/satisfaction.md).
// The face listens to every popularity change and shows only the one its own customer caused; a client's
// popularity changes come from the field mirror with no customer, so its replicas never showed one.
// Game thread only.
#include "core/protocol/CustomerMessages.h"
#include "game/SyncSystem.h"

#include <vector>

namespace gsscoop::game
{

class CustomerShare;
class HookCall;

class CustomerMoods final : public SyncSystem
{
  public:
    explicit CustomerMoods(CustomerShare& customers) : m_customers(customers) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void stop() override;
    void tick(SyncContext& ctx) override;

  private:
    void on_update(HookCall& call);               // host
    void show(const core::CustomerMoodMsg& mood); // client

    CustomerShare& m_customers;
    std::vector<core::CustomerMoodMsg> m_outgoing;
    bool m_logged_missing{};
};

} // namespace gsscoop::game
