#include "CheckoutView.h"

#include <format>

namespace gsscoop::core
{
namespace
{

BeltChange clear_of(PlayerId id)
{
    return BeltChange{BeltChange::Kind::Clear, id};
}

} // namespace

std::vector<BeltChange> CheckoutView::on_event(PlayerId from, const CheckoutEventMsg& msg, double now)
{
    std::vector<BeltChange> changes;
    auto it = m_belts.find(from);
    if (msg.step == CheckoutStep::End)
    {
        if (it != m_belts.end() && it->second.station == msg.station)
        {
            changes.push_back(clear_of(from));
            m_belts.erase(it);
        }
        return changes;
    }
    if (it != m_belts.end() && it->second.station != msg.station)
    {
        changes.push_back(clear_of(from));
        m_belts.erase(it);
        it = m_belts.end();
    }
    if (it == m_belts.end())
    {
        it = m_belts.emplace(from, Belt{msg.station}).first;
    }
    Belt& belt = it->second;
    belt.heard = now;
    belt.counters = msg.counters;
    if (msg.step == CheckoutStep::ItemAdded)
    {
        auto item = belt.items.find(msg.slot);
        if (item != belt.items.end() && item->second.product == msg.product)
        {
            return changes;
        }
        if (item != belt.items.end())
        {
            changes.push_back(BeltChange{BeltChange::Kind::Remove, from, msg.slot});
        }
        belt.items[msg.slot] = BeltItem{msg.product, msg.scale};
        changes.push_back(BeltChange{BeltChange::Kind::Add, from, msg.slot, msg.product, msg.scale});
    }
    else if (msg.step == CheckoutStep::ItemGone && belt.items.erase(msg.slot) > 0)
    {
        BeltChange gone{BeltChange::Kind::Remove, from, msg.slot};
        gone.failed = msg.outcome == k_item_failed;
        changes.push_back(gone);
    }
    return changes;
}

std::vector<BeltItemPose> CheckoutView::on_items(PlayerId from, const CheckoutItemsMsg& msg, double now)
{
    std::vector<BeltItemPose> known;
    auto it = m_belts.find(from);
    if (it == m_belts.end() || it->second.station != msg.station || msg.seq <= it->second.last_seq)
    {
        return known;
    }
    Belt& belt = it->second;
    belt.last_seq = msg.seq;
    belt.heard = now;
    for (const BeltItemPose& pose : msg.items)
    {
        if (belt.items.contains(pose.slot))
        {
            known.push_back(pose);
        }
    }
    return known;
}

bool CheckoutView::on_fuel(PlayerId from, const FuelProgressMsg& msg, double now)
{
    std::uint32_t& last = m_fuel_seq[from];
    if (msg.seq <= last)
    {
        return false;
    }
    last = msg.seq;
    if (!msg.active)
    {
        m_fills.erase(from);
        return true;
    }
    m_fills[from] = Fill{msg.station, msg.litres, msg.target, now};
    return true;
}

std::vector<BeltChange> CheckoutView::expire(double now)
{
    std::vector<BeltChange> changes;
    for (auto it = m_belts.begin(); it != m_belts.end();)
    {
        if (now - it->second.heard > k_belt_quiet_for)
        {
            changes.push_back(clear_of(it->first));
            it = m_belts.erase(it);
        }
        else
        {
            ++it;
        }
    }
    std::erase_if(m_fills, [&](const auto& kv) { return now - kv.second.heard > k_fuel_quiet_for; });
    return changes;
}

std::vector<BeltChange> CheckoutView::drop_player(PlayerId id)
{
    std::vector<BeltChange> changes;
    if (m_belts.erase(id) > 0)
    {
        changes.push_back(clear_of(id));
    }
    m_fills.erase(id);
    m_fuel_seq.erase(id);
    return changes;
}

void CheckoutView::clear()
{
    m_belts.clear();
    m_fills.clear();
    m_fuel_seq.clear();
}

const CheckoutView::Belt* CheckoutView::belt(PlayerId id) const
{
    auto it = m_belts.find(id);
    return it == m_belts.end() ? nullptr : &it->second;
}

const CheckoutView::Fill* CheckoutView::fill(PlayerId id) const
{
    auto it = m_fills.find(id);
    return it == m_fills.end() ? nullptr : &it->second;
}

std::string CheckoutView::activity(PlayerId id) const
{
    if (const Belt* b = belt(id))
    {
        return checkout_text(b->counters);
    }
    if (const Fill* f = fill(id))
    {
        return fuel_text(f->litres, f->target);
    }
    return {};
}

std::string checkout_text(const CheckoutCounters& counters)
{
    if (counters.products == 0)
    {
        return "At the register";
    }
    std::string text = std::format("Checkout: {} of {} scanned", counters.scanned, counters.products);
    if (counters.failed > 0)
    {
        text += std::format(", {} missed", counters.failed);
    }
    return text;
}

std::string fuel_text(float litres, float target)
{
    if (target > 0.f)
    {
        return std::format("Fuelling: {:.1f} of {:.1f} L", litres, target);
    }
    return std::format("Fuelling: {:.1f} L", litres);
}

} // namespace gsscoop::core
