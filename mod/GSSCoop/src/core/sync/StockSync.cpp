#include "StockSync.h"

#include <iterator>

namespace gsscoop::core
{
namespace
{

StockCounts without_zeros(const StockCounts& counts)
{
    StockCounts out;
    for (const auto& [item, amount] : counts)
    {
        if (amount > 0)
        {
            out.emplace(item, amount);
        }
    }
    return out;
}

std::int32_t count_of(const StockCounts& counts, const std::string& item)
{
    const auto it = counts.find(item);
    return it == counts.end() ? 0 : it->second;
}

} // namespace

std::vector<StockChange> StockSync::observe(NetId shelf, const StockCounts& counts)
{
    auto it = m_known.find(shelf);
    if (it == m_known.end())
    {
        m_known.emplace(shelf, without_zeros(counts));
        return {};
    }
    StockCounts& known = it->second;
    std::vector<StockChange> changes;
    // Both are sorted by item, so one pass finds every difference without copying either.
    auto k = known.begin();
    auto c = counts.begin();
    while (k != known.end() || c != counts.end())
    {
        const int order = k == known.end() ? 1 : c == counts.end() ? -1 : k->first.compare(c->first);
        const std::string& item = order <= 0 ? k->first : c->first;
        const std::int32_t before = order <= 0 ? k->second : 0;
        const std::int32_t now = order >= 0 ? c->second : 0;
        if (now != before)
        {
            changes.push_back(StockChange{item, now - before, now});
        }
        k = order <= 0 ? std::next(k) : k;
        c = order >= 0 ? std::next(c) : c;
    }
    if (!changes.empty())
    {
        known = without_zeros(counts);
    }
    return changes;
}

void StockSync::set_known(NetId shelf, const std::string& item, std::int32_t amount)
{
    StockCounts& known = m_known[shelf];
    if (amount > 0)
    {
        known[item] = amount;
    }
    else
    {
        known.erase(item);
    }
}

std::int32_t StockSync::known(NetId shelf, const std::string& item) const
{
    const auto it = m_known.find(shelf);
    return it == m_known.end() ? 0 : count_of(it->second, item);
}

const StockCounts* StockSync::known_counts(NetId shelf) const
{
    const auto it = m_known.find(shelf);
    return it == m_known.end() ? nullptr : &it->second;
}

std::vector<std::string> StockSync::known_items(NetId shelf) const
{
    std::vector<std::string> out;
    if (const auto it = m_known.find(shelf); it != m_known.end())
    {
        for (const auto& [item, amount] : it->second)
        {
            out.push_back(item);
        }
    }
    return out;
}

} // namespace gsscoop::core
