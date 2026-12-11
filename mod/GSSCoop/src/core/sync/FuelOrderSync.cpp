#include "FuelOrderSync.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

constexpr float k_epsilon = 0.01f;

} // namespace

float fuel_gained(float before, float after)
{
    if (!std::isfinite(before) || !std::isfinite(after))
    {
        return 0.f;
    }
    const float gain = after - before;
    return gain >= k_epsilon ? gain : 0.f;
}

std::vector<HeldFuel::Order> HeldFuel::observe(float pending)
{
    std::vector<Order> taken;
    if (!std::isfinite(pending))
    {
        return taken;
    }
    const float drop = m_known ? *m_known - pending : 0.f;
    m_known = pending;
    float left = drop;
    for (auto& order : m_orders)
    {
        if (left < k_epsilon)
        {
            break;
        }
        const float part = std::min(order.litres, left);
        order.litres -= part;
        left -= part;
        taken.push_back(Order{order.player, part, order.due});
    }
    std::erase_if(m_orders, [](const Order& o) { return o.litres < k_epsilon; });
    return taken;
}

void HeldFuel::add(PlayerId player, float litres, double due)
{
    if (std::isfinite(litres) && litres >= k_epsilon)
    {
        m_orders.push_back(Order{player, litres, due});
    }
}

bool HeldFuel::any_due(double now) const
{
    return std::ranges::any_of(m_orders, [now](const Order& o) { return o.due <= now; });
}

std::vector<HeldFuel::Order> HeldFuel::take_due(double now, float pending)
{
    std::vector<Order> due;
    float left = std::isfinite(pending) ? std::max(pending, 0.f) : 0.f;
    for (const auto& order : m_orders)
    {
        if (order.due > now)
        {
            continue;
        }
        const float part = std::min(order.litres, left);
        left -= part;
        if (part >= k_epsilon)
        {
            due.push_back(Order{order.player, part, order.due});
        }
    }
    std::erase_if(m_orders, [now](const Order& o) { return o.due <= now; });
    return due;
}

float HeldFuel::total() const
{
    float sum = 0.f;
    for (const auto& order : m_orders)
    {
        sum += order.litres;
    }
    return sum;
}

} // namespace gsscoop::core
