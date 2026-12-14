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
    m_echo.clear();
    m_listed.clear();
}

void StockReplica::set_contents(NetId store, StockCounts counts)
{
    m_pending[store] = Pending{true, std::move(counts)};
    m_fresh.insert(store);
    forget_echoes(store);
}

void StockReplica::set_stock(NetId store, const std::string& item, std::int32_t amount, std::uint32_t answers)
{
    // merged into waiting contents if there are some, otherwise it only touches this item
    m_pending[store].counts[item] = amount;
    m_fresh.insert(store);
    if (const auto it = m_echo.find({store, item}); it != m_echo.end())
    {
        it->second.heard(answers);
    }
}

std::uint32_t StockReplica::sent(NetId store, const std::string& item, double now)
{
    const std::uint32_t seq = m_seq.next();
    m_echo[{store, item}].sent(seq, now);
    return seq;
}

void StockReplica::forget_echoes(NetId store)
{
    std::erase_if(m_echo, [store](const auto& kv) { return kv.first.first == store; });
}

bool StockReplica::newer_here(NetId store, const std::string& item, const std::vector<StockChange>& local,
                              double now) const
{
    // A change this very reading found goes to the host right after, so the host's count is older than it.
    if (std::any_of(local.begin(), local.end(), [&](const StockChange& c) { return c.item == item; }))
    {
        return true;
    }
    const auto it = m_echo.find({store, item});
    return it != m_echo.end() && it->second.waiting(now);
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

StockReplica::Applied StockReplica::apply(NetId store, const StockCounts& current, const SetFn& set, double now)
{
    Applied out;
    const auto it = m_pending.find(store);
    if (it == m_pending.end())
    {
        return out;
    }
    // Changes made here since the last poll go to the host before they are overwritten, or they would be lost.
    out.local = m_sync.observe(store, current);
    const bool full = it->second.full;
    StockCounts wanted = it->second.counts;
    if (full)
    {
        for (const auto& item : m_sync.known_items(store))
        {
            wanted.try_emplace(item, 0);
        }
    }
    StockCounts held;
    for (const auto& [item, amount] : wanted)
    {
        if (!full && newer_here(store, item, out.local, now))
        {
            held.emplace(item, amount);
        }
        else if (const auto actual = set(item, amount))
        {
            m_sync.set_known(store, item, *actual);
        }
        else
        {
            out.done = false;
        }
    }
    out.held = held.size();
    std::erase_if(m_echo, [now](const auto& kv) { return !kv.second.waiting(now); });
    if (out.done && held.empty())
    {
        m_pending.erase(it);
    }
    else if (out.done)
    {
        it->second.counts = std::move(held);
    }
    return out;
}

std::vector<NetId> StockReplica::drop_unlisted(const std::function<bool(NetId)>& listed)
{
    std::vector<NetId> gone;
    const auto check = [&](NetId store) {
        if (listed(store))
        {
            m_listed.insert(store);
        }
        else if (m_listed.erase(store) > 0)
        {
            gone.push_back(store);
        }
    };
    for (const auto& [store, counts] : m_sync.all())
    {
        check(store);
    }
    for (const auto& [store, pending] : m_pending)
    {
        check(store);
    }
    for (const NetId store : gone)
    {
        m_sync.forget(store);
        m_pending.erase(store);
        m_fresh.erase(store);
        forget_echoes(store);
    }
    return gone;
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
