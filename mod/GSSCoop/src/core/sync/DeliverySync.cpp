#include "DeliverySync.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace gsscoop::core
{

DeliveryTruckMsg truck_msg(NetId truck, const TruckState& state)
{
    return DeliveryTruckMsg{truck, state.flags, items_of(state.cargo)};
}

TruckState truck_state(const DeliveryTruckMsg& msg)
{
    return TruckState{msg.flags, counts_of(msg.cargo)};
}

StockCounts counts_of(const std::vector<ShelfItem>& items)
{
    StockCounts out;
    for (const auto& it : items)
    {
        if (it.amount > 0)
        {
            out[it.item] += it.amount;
        }
    }
    return out;
}

std::vector<ShelfItem> items_of(const StockCounts& counts)
{
    std::vector<ShelfItem> out;
    for (const auto& [item, amount] : counts)
    {
        if (amount > 0)
        {
            out.push_back(ShelfItem{item, amount});
        }
    }
    return out;
}

std::int32_t total(const StockCounts& counts)
{
    std::int32_t sum = 0;
    for (const auto& [item, amount] : counts)
    {
        sum += std::max(amount, 0);
    }
    return sum;
}

StockCounts gained(const StockCounts& before, const StockCounts& after)
{
    StockCounts out;
    for (const auto& [item, amount] : after)
    {
        const auto it = before.find(item);
        const std::int32_t had = it == before.end() ? 0 : it->second;
        if (amount > had)
        {
            out[item] = amount - had;
        }
    }
    return out;
}

StockCounts overlap(const StockCounts& wanted, const StockCounts& available)
{
    StockCounts out;
    for (const auto& [item, amount] : wanted)
    {
        const auto it = available.find(item);
        const std::int32_t n = it == available.end() ? 0 : std::min(amount, it->second);
        if (n > 0)
        {
            out[item] = n;
        }
    }
    return out;
}

std::optional<DeliveryTruckMsg> DeliveryHost::observe(NetId truck, const TruckState& state)
{
    if (truck == k_no_entity)
    {
        return std::nullopt;
    }
    const auto it = m_sent.find(truck);
    if (it != m_sent.end() && it->second == state)
    {
        return std::nullopt;
    }
    m_sent[truck] = state;
    return truck_msg(truck, state);
}

std::vector<DeliveryTruckMsg> DeliveryHost::drop_missing(const std::set<NetId>& live)
{
    std::vector<DeliveryTruckMsg> out;
    for (auto it = m_sent.begin(); it != m_sent.end();)
    {
        if (live.contains(it->first))
        {
            ++it;
            continue;
        }
        out.push_back(DeliveryTruckMsg{it->first, k_truck_gone, {}});
        it = m_sent.erase(it);
    }
    return out;
}

std::vector<DeliveryTruckMsg> DeliveryHost::snapshot() const
{
    std::vector<DeliveryTruckMsg> out;
    for (const auto& [truck, state] : m_sent)
    {
        out.push_back(truck_msg(truck, state));
    }
    return out;
}

bool DeliveryHost::grant(NetId truck, PlayerId player, const StockCounts& cargo)
{
    if (truck == k_no_entity || player == k_no_player || total(cargo) <= 0 || m_grants.contains(truck))
    {
        return false;
    }
    m_grants[truck] = Grant{player, cargo};
    return true;
}

PlayerId DeliveryHost::carrier(NetId truck) const
{
    const auto it = m_grants.find(truck);
    return it == m_grants.end() ? k_no_player : it->second.player;
}

std::optional<StockCounts> DeliveryHost::finish(NetId truck, PlayerId player)
{
    const auto it = m_grants.find(truck);
    if (it == m_grants.end() || it->second.player != player)
    {
        return std::nullopt;
    }
    StockCounts cargo = std::move(it->second.cargo);
    m_grants.erase(it);
    return cargo;
}

std::vector<StockCounts> DeliveryHost::release_all(PlayerId player)
{
    std::vector<StockCounts> out;
    for (auto it = m_grants.begin(); it != m_grants.end();)
    {
        if (it->second.player != player)
        {
            ++it;
            continue;
        }
        out.push_back(std::move(it->second.cargo));
        it = m_grants.erase(it);
    }
    return out;
}

std::vector<StockCounts> DeliveryHost::release_everyone()
{
    std::vector<StockCounts> out;
    for (auto& [truck, grant] : m_grants)
    {
        out.push_back(std::move(grant.cargo));
    }
    m_grants.clear();
    return out;
}

void DeliveryHost::clear()
{
    m_sent.clear();
    m_grants.clear();
}

void DeliveryClient::on_state(const DeliveryTruckMsg& msg)
{
    if (msg.flags & k_truck_gone)
    {
        m_trucks.erase(msg.truck);
    }
    else
    {
        m_trucks[msg.truck] = truck_state(msg);
    }
}

const TruckState* DeliveryClient::find(NetId truck) const
{
    const auto it = m_trucks.find(truck);
    return it == m_trucks.end() ? nullptr : &it->second;
}

void HeldOrders::add(PlayerId player, const StockCounts& items, double due)
{
    if (total(items) > 0)
    {
        m_orders.push_back(Order{player, items, due});
    }
}

std::vector<HeldOrders::Order> HeldOrders::take_due(double now)
{
    std::vector<Order> due;
    const auto split =
        std::stable_partition(m_orders.begin(), m_orders.end(), [now](const Order& o) { return o.due > now; });
    std::move(split, m_orders.end(), std::back_inserter(due));
    m_orders.erase(split, m_orders.end());
    return due;
}

bool carry_event(const PalletCarryMsg& a, const PalletCarryMsg& b)
{
    return a.carrying != b.carrying || a.mesh != b.mesh;
}

std::optional<PalletCarryMsg> CarryReporter::next(const PalletCarryMsg& state, double now)
{
    PalletCarryMsg msg = state;
    msg.sender = k_no_player;
    msg.seq = 0;
    if (!msg.carrying)
    {
        msg = PalletCarryMsg{};
    }
    const auto moved = [&] {
        const float dx = msg.offset.x - m_sent.offset.x;
        const float dy = msg.offset.y - m_sent.offset.y;
        const float dz = msg.offset.z - m_sent.offset.z;
        return dx * dx + dy * dy + dz * dz >= k_move_cm * k_move_cm || std::abs(msg.yaw - m_sent.yaw) >= k_turn_deg;
    };
    if (carry_event(msg, m_sent))
    {
        m_channel = m_stream.event();
    }
    else if (msg.carrying && now >= m_next && moved())
    {
        m_channel = m_stream.moving(now);
    }
    else if (m_stream.settled(now) && msg.carrying)
    {
        m_channel = Channel::Reliable;
    }
    else
    {
        return std::nullopt;
    }
    m_sent = msg;
    m_next = now + k_interval;
    msg.seq = ++m_seq;
    return msg;
}

void CarryReporter::reset()
{
    m_sent = PalletCarryMsg{};
    m_next = 0.0;
    m_stream.reset();
    m_channel = Channel::Reliable;
}

void CarryBoard::set(PlayerId player, const PalletCarryMsg& msg)
{
    if (player == k_no_player)
    {
        return;
    }
    if (!msg.carrying)
    {
        m_carrying.erase(player);
        return;
    }
    PalletCarryMsg& entry = m_carrying[player];
    entry = msg;
    entry.sender = player;
}

const PalletCarryMsg* CarryBoard::find(PlayerId player) const
{
    const auto it = m_carrying.find(player);
    return it == m_carrying.end() ? nullptr : &it->second;
}

std::vector<PalletCarryMsg> CarryBoard::snapshot() const
{
    std::vector<PalletCarryMsg> out;
    for (const auto& [player, msg] : m_carrying)
    {
        out.push_back(msg);
    }
    return out;
}

} // namespace gsscoop::core
