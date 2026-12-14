#include "StateDigest.h"

#include "ClockSync.h"
#include "core/Hash.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace gsscoop::core
{
namespace
{

// The host's level goes out at most twice a second, and a pump moves a few litres in that time.
constexpr float k_tank_slack = 2.f;

constexpr const char* k_part_names[] = {"money", "time", "entities", "shelves", "warehouse", "fuel tank", "sublevels"};

std::int64_t cents(float money)
{
    return std::llround(static_cast<double>(money) * 100.0);
}

} // namespace

std::uint32_t digest_stock(const std::map<NetId, StockCounts>& stores)
{
    Fnv1a hash;
    for (const auto& [store, counts] : stores)
    {
        bool store_added = false;
        for (const auto& [item, amount] : counts)
        {
            if (amount <= 0)
            {
                continue;
            }
            if (!std::exchange(store_added, true))
            {
                hash.add_int(store);
            }
            // the length keeps "ab" + 1 apart from "a" + "b..."
            hash.add_int(static_cast<std::uint32_t>(item.size())).add(item).add_int(amount);
        }
    }
    return hash.value32();
}

std::uint32_t digest_ids(std::vector<NetId> ids)
{
    std::sort(ids.begin(), ids.end());
    Fnv1a hash;
    for (const NetId id : ids)
    {
        hash.add_int(id);
    }
    return hash.value32();
}

std::uint8_t compare(const StateDigest& host, const StateDigest& local)
{
    namespace part = digest_part;
    const std::uint8_t both = host.parts & local.parts;
    std::uint8_t out = 0;
    if ((both & part::k_money) && std::llabs(cents(host.money) - cents(local.money)) > 1)
    {
        out |= part::k_money;
    }
    // The client snaps at k_snap_minutes, and the two clocks are read a moment apart.
    const std::int64_t minutes = std::int64_t{host.minutes} - std::int64_t{local.minutes};
    if ((both & part::k_time) && std::llabs(minutes) > ClockSync::k_snap_minutes)
    {
        out |= part::k_time;
    }
    if ((both & part::k_entities) && (host.entities != local.entities || host.entity_hash != local.entity_hash))
    {
        out |= part::k_entities;
    }
    if ((both & part::k_shelves) && host.shelf_hash != local.shelf_hash)
    {
        out |= part::k_shelves;
    }
    if ((both & part::k_warehouse) && host.warehouse_hash != local.warehouse_hash)
    {
        out |= part::k_warehouse;
    }
    if ((both & part::k_tank) && std::fabs(host.tank - local.tank) > k_tank_slack)
    {
        out |= part::k_tank;
    }
    if ((both & part::k_levels) && (host.levels != local.levels || host.level_hash != local.level_hash))
    {
        out |= part::k_levels;
    }
    return out;
}

std::string part_names(std::uint8_t parts)
{
    std::string out;
    for (std::size_t i = 0; i < std::size(k_part_names); ++i)
    {
        if (parts & (1u << i))
        {
            out += (out.empty() ? "" : ", ") + std::string(k_part_names[i]);
        }
    }
    return out;
}

DesyncTracker::Result DesyncTracker::observe(std::uint8_t checked, std::uint8_t differing)
{
    Result out;
    for (int i = 0; i < 8; ++i)
    {
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << i);
        if (!(checked & bit))
        {
            continue;
        }
        if (!(differing & bit))
        {
            m_strikes[i] = 0;
            m_requests[i] = 0;
            continue;
        }
        if (m_requests[i] >= k_max_requests || ++m_strikes[i] < k_strikes)
        {
            continue;
        }
        m_strikes[i] = 0;
        out.request |= bit;
        if (++m_requests[i] == k_max_requests)
        {
            out.given_up |= bit;
        }
    }
    return out;
}

void DesyncTracker::reset()
{
    std::fill(std::begin(m_strikes), std::end(m_strikes), std::uint8_t{0});
    std::fill(std::begin(m_requests), std::end(m_requests), std::uint8_t{0});
}

bool ResyncLimiter::allow(PlayerId player, double now)
{
    const auto it = m_last.find(player);
    if (it != m_last.end() && now - it->second < k_interval)
    {
        return false;
    }
    m_last[player] = now;
    return true;
}

} // namespace gsscoop::core
