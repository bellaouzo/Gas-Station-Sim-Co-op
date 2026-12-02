#include "RemoteCheckout.h"

#include <vector>

namespace gsscoop::game
{

void RemoteCheckout::start(core::Role role, EntityRegistry& entities, CustomerShare& customers)
{
    stop();
    m_role = role;
    if (role == core::Role::Host)
    {
        m_host.start(entities, customers);
    }
    else
    {
        m_client.start(entities, customers);
    }
}

void RemoteCheckout::stop()
{
    m_client.stop();
    m_host.detach();
}

void RemoteCheckout::detach()
{
    m_client.detach();
    m_host.detach();
}

void RemoteCheckout::tick(core::Session& session, double now)
{
    std::vector<core::Message> out;
    m_host.tick(now, out);
    m_client.tick(now, out);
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
