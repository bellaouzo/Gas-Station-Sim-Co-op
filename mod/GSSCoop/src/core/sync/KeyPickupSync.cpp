#include "KeyPickupSync.h"

namespace gsscoop::core
{

bool KeyPickupSync::take(const KeyPickup& p)
{
    if (!p.valid() || m_taken.size() >= k_max_pickups || !m_paths.insert(p.pickup).second)
    {
        return false;
    }
    m_taken.push_back(p);
    return true;
}

std::vector<KeyPickup> KeyPickupSync::receive(const std::vector<KeyPickup>& list)
{
    std::vector<KeyPickup> fresh;
    for (const KeyPickup& p : list)
    {
        if (take(p))
        {
            fresh.push_back(p);
        }
    }
    return fresh;
}

bool KeyPickupSync::report(const std::string& pickup)
{
    return !pickup.empty() && !m_paths.contains(pickup) && m_reported.insert(pickup).second;
}

void KeyPickupSync::reset()
{
    m_taken.clear();
    m_paths.clear();
    m_reported.clear();
}

} // namespace gsscoop::core
