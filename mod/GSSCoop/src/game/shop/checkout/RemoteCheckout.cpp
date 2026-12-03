#include "RemoteCheckout.h"

#include "CashRegister.h"
#include "game/engine/HookRegistry.h"

#include <vector>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_task_result = "/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:Task Result";

} // namespace

void RemoteCheckout::install(HookRegistry& hooks)
{
    m_client.install(hooks);
    m_fuel.install(hooks);
    // A replica must never pay locally. One handler for both, since only the first handler that blocks
    // a function sees the call.
    hooks.block(k_task_result, cash::k_system, [this](HookCall& call) {
        const bool checkout = m_client.on_task_result(call);
        const bool fuel = m_fuel.on_task_result(call);
        return checkout || fuel;
    });
}

void RemoteCheckout::start(core::Role role, EntityRegistry& entities, CustomerShare& customers,
                           const PuppetManager& puppets)
{
    stop();
    m_role = role;
    if (role == core::Role::Host)
    {
        m_host.start(entities, customers, puppets);
    }
    else
    {
        m_client.start(entities, customers);
        m_fuel.start(entities, customers);
    }
}

void RemoteCheckout::stop()
{
    m_client.stop();
    m_fuel.stop();
    m_host.stop();
}

void RemoteCheckout::detach()
{
    m_client.detach();
    m_fuel.detach();
    m_host.detach();
}

void RemoteCheckout::tick(core::Session& session, double now)
{
    std::vector<core::Message> out;
    m_host.tick(now, out);
    m_client.tick(now, out);
    m_fuel.tick(now, out);
    for (const auto& msg : out)
    {
        if (m_role == core::Role::Host)
        {
            session.broadcast(msg);
        }
        else
        {
            session.send_to_host(msg);
        }
    }
}

} // namespace gsscoop::game
