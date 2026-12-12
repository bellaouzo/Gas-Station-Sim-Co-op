#include "KeyBuySync.h"

namespace gsscoop::core
{

bool KeyBuySync::add(const std::string& item)
{
    if (item.empty() || item.size() > k_max_pickup_path || m_items.size() >= k_max_key_buys ||
        !m_set.insert(item).second)
    {
        return false;
    }
    m_items.push_back(item);
    return true;
}

std::vector<std::string> KeyBuySync::receive(const std::vector<std::string>& list)
{
    std::vector<std::string> fresh;
    for (const std::string& item : list)
    {
        if (add(item) && !m_reported.contains(item))
        {
            fresh.push_back(item);
        }
    }
    return fresh;
}

bool KeyBuySync::report(const std::string& item)
{
    return !item.empty() && !m_set.contains(item) && m_reported.insert(item).second;
}

void KeyBuySync::reset()
{
    m_items.clear();
    m_set.clear();
    m_reported.clear();
}

} // namespace gsscoop::core
