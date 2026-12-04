#include "StockReplica.h"

#include "core/DumpText.h"

#include <algorithm>
#include <format>
#include <limits>
#include <utility>

namespace gsscoop::core
{

void StockReplica::reset()
{
    m_sync.reset();
    m_pending.clear();
    m_fresh.clear();
}

void StockReplica::set_contents(NetId store, StockCounts counts)
{
    m_pending[store] = Pending{true, std::move(counts)};
    m_fresh.insert(store);
}

void StockReplica::set_stock(NetId store, const std::string& item, std::int32_t amount)
{
    // merged into waiting contents if there are some, otherwise it only touches this item
    m_pending[store].counts[item] = amount;
    m_fresh.insert(store);
}

std::vector<NetId> StockReplica::take_due(bool all)
{
    std::vector<NetId> due;
    for (const auto& [store, pending] : m_pending)
    {
        if (all || m_fresh.contains(store))
        {
            due.push_back(store);
        }
    }
    m_fresh.clear();
    return due;
}

StockReplica::Applied StockReplica::apply(NetId store, const StockCounts& current, const SetFn& set)
{
    Applied out;
    const auto it = m_pending.find(store);
    if (it == m_pending.end())
    {
        return out;
    }
    // Changes made here since the last poll go to the host before they are overwritten, or they would be lost.
    out.local = m_sync.observe(store, current);
    StockCounts wanted = it->second.counts;
    if (it->second.full)
    {
        for (const auto& item : m_sync.known_items(store))
        {
            wanted.try_emplace(item, 0);
        }
    }
    for (const auto& [item, amount] : wanted)
    {
        if (const auto actual = set(item, amount))
        {
            m_sync.set_known(store, item, *actual);
        }
        else
        {
            out.done = false;
        }
    }
    if (out.done)
    {
        m_pending.erase(it);
    }
    return out;
}

std::vector<std::string> StockReplica::describe(std::string_view store_name) const
{
    std::vector<std::string> out;
    for (const auto& [store, counts] : m_sync.all())
    {
        out.push_back(std::format("{} {}: {}", store_name, store, counts_text(counts)));
    }
    for (const auto& [store, pending] : m_pending)
    {
        out.push_back(std::format("{} {} waits for the host's {}: {}", store_name, store,
                                  pending.full ? "contents" : "counts", counts_text(pending.counts)));
    }
    return out;
}

std::int32_t StockReplica::target(std::int32_t current, std::int32_t delta)
{
    constexpr std::int64_t k_max = std::numeric_limits<std::int32_t>::max();
    return static_cast<std::int32_t>(std::clamp<std::int64_t>(std::int64_t{current} + delta, 0, k_max));
}

void ExpectedGains::expect(const StockCounts& counts)
{
    for (const auto& [item, amount] : counts)
    {
        if (amount > 0)
        {
            m_left[item] += amount;
        }
    }
}

StockCounts ExpectedGains::absorb(std::vector<StockChange>& changes)
{
    StockCounts taken;
    for (auto& change : changes)
    {
        const auto it = m_left.find(change.item);
        if (change.delta <= 0 || it == m_left.end())
        {
            continue;
        }
        const std::int32_t n = std::min(change.delta, it->second);
        change.delta -= n;
        taken[change.item] += n;
        if ((it->second -= n) <= 0)
        {
            m_left.erase(it);
        }
    }
    std::erase_if(changes, [](const StockChange& c) { return c.delta == 0; });
    return taken;
}

StockCounts ExpectedGains::take_left()
{
    return std::exchange(m_left, {});
}

} // namespace gsscoop::core
