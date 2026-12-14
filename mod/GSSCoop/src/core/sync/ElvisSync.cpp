#include "ElvisSync.h"

namespace gsscoop::core
{

void ElvisFades::start(NetId id, double now)
{
    if (id != k_no_entity)
    {
        m_started.try_emplace(id, now);
    }
}

std::vector<NetId> ElvisFades::overdue(double now)
{
    std::vector<NetId> out;
    for (auto it = m_started.begin(); it != m_started.end();)
    {
        if (now - it->second >= k_elvis_fade_wait)
        {
            out.push_back(it->first);
            it = m_started.erase(it);
        }
        else
        {
            ++it;
        }
    }
    return out;
}

bool skip_elvis_appear(bool showing_host, bool replica, bool appear, bool host_fade)
{
    return showing_host && replica && !appear && !host_fade;
}

} // namespace gsscoop::core
