#include "CheckoutFeed.h"

#include "core/protocol/Checks.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gsscoop::core
{

void CheckoutFeed::clear()
{
    m_station = k_no_entity;
    m_counters = {};
    m_items.clear();
    m_events.clear();
    m_poses.reset();
}

std::uint16_t CheckoutFeed::next_slot()
{
    if (++m_last_slot == 0)
    {
        m_last_slot = 1;
    }
    return m_last_slot;
}

CheckoutEventMsg CheckoutFeed::event(CheckoutStep step) const
{
    CheckoutEventMsg msg;
    msg.station = m_station;
    msg.step = step;
    msg.counters = m_counters;
    return msg;
}

CheckoutEventMsg CheckoutFeed::added(const Item& item) const
{
    CheckoutEventMsg msg = event(CheckoutStep::ItemAdded);
    msg.slot = item.slot;
    msg.product = item.product;
    msg.scale = item.scale;
    return msg;
}

void CheckoutFeed::begin(const RegisterReading& reading, double now)
{
    m_station = reading.station;
    m_counters = reading.counters;
    m_items.clear();
    m_events.push_back(event(CheckoutStep::Begin));
    m_refresh_at = now + k_refresh;
}

void CheckoutFeed::end()
{
    m_events.push_back(event(CheckoutStep::End));
    m_station = k_no_entity;
    m_counters = {};
    m_items.clear();
    m_poses.reset();
}

void CheckoutFeed::read(const std::optional<RegisterReading>& reading, double now)
{
    if (!reading || reading->station == k_no_entity)
    {
        if (active())
        {
            end();
        }
        return;
    }
    if (reading->station != m_station)
    {
        if (active())
        {
            end();
        }
        begin(*reading, now);
    }
    // A failed product is destroyed at once, so the counter rising tells why it left.
    int newly_failed = std::max(0, int{reading->counters.failed} - int{m_counters.failed});
    const bool counted = reading->counters != m_counters;
    m_counters = reading->counters;

    for (auto& [key, item] : m_items)
    {
        item.seen = false;
    }
    std::vector<BeltItemPose> poses;
    for (const BeltReading& r : reading->items)
    {
        auto it = m_items.find(r.key);
        if (it == m_items.end())
        {
            if (m_items.size() >= k_max_belt_items)
            {
                continue;
            }
            Item item;
            item.slot = next_slot();
            item.product = r.product;
            item.scale = r.scale;
            it = m_items.emplace(r.key, std::move(item)).first;
            m_events.push_back(added(it->second));
        }
        Item& item = it->second;
        item.seen = true;
        if (item.gate.due(now, 0.0, r.pos, r.rot))
        {
            poses.push_back(BeltItemPose{item.slot, static_cast<std::uint8_t>(r.flags & k_belt_flags), r.pos, r.rot});
        }
    }
    for (auto it = m_items.begin(); it != m_items.end();)
    {
        if (it->second.seen)
        {
            ++it;
            continue;
        }
        CheckoutEventMsg gone = event(CheckoutStep::ItemGone);
        gone.slot = it->second.slot;
        gone.outcome = newly_failed > 0 ? k_item_failed : k_item_removed;
        newly_failed = std::max(0, newly_failed - 1);
        m_events.push_back(gone);
        it = m_items.erase(it);
    }
    if (counted)
    {
        m_events.push_back(event(CheckoutStep::Counters));
    }
    if (now >= m_refresh_at)
    {
        m_refresh_at = now + k_refresh;
        m_events.push_back(event(CheckoutStep::Begin));
        for (const auto& [key, item] : m_items)
        {
            m_events.push_back(added(item));
        }
    }
    if (!poses.empty())
    {
        m_poses = CheckoutItemsMsg{k_no_player, m_station, ++m_seq, now, std::move(poses)};
    }
}

std::vector<CheckoutEventMsg> CheckoutFeed::take_events()
{
    return std::exchange(m_events, {});
}

std::optional<CheckoutItemsMsg> CheckoutFeed::take_poses()
{
    return std::exchange(m_poses, std::nullopt);
}

std::optional<FuelProgressMsg> FuelFeed::read(const std::optional<Fill>& fill)
{
    if (!fill || fill->station == k_no_entity)
    {
        if (!active())
        {
            return std::nullopt;
        }
        const NetId station = std::exchange(m_station, k_no_entity);
        return FuelProgressMsg{k_no_player, station, ++m_seq, false, m_last.litres, m_last.target};
    }
    m_station = fill->station;
    m_last = *fill;
    const auto litres = [](float v) { return std::isfinite(v) ? std::clamp(v, 0.f, k_max_litres) : 0.f; };
    m_last.litres = litres(m_last.litres);
    m_last.target = litres(m_last.target);
    return FuelProgressMsg{k_no_player, m_station, ++m_seq, true, m_last.litres, m_last.target};
}

} // namespace gsscoop::core
