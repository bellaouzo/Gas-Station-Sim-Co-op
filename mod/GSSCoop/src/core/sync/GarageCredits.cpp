#include "GarageCredits.h"

#include "core/protocol/GarageMessages.h"

#include <algorithm>

namespace gsscoop::core
{

void GarageCredits::fixed(NetId car, std::size_t part, PlayerId by)
{
    if (car != k_no_entity && by != k_no_player)
    {
        m_cars[car][part] = by;
    }
}

void GarageCredits::forget(NetId car)
{
    m_cars.erase(car);
}

void GarageCredits::drop_player(PlayerId player)
{
    // Their parts stay theirs, so they don't count as the host's; nobody is credited for them.
    for (auto& entry : m_cars)
    {
        for (auto& fix : entry.second)
        {
            fix.second = fix.second == player ? k_no_player : fix.second;
        }
    }
}

GarageSplit GarageCredits::split(NetId car, const Bytes& parts) const
{
    GarageSplit out;
    out.host_keeps = false;
    const auto found = m_cars.find(car);
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        if (!(parts[i] & k_part_needs_fixing))
        {
            continue;
        }
        if (parts[i] & k_part_broken)
        {
            out.host_keeps = true;
            continue;
        }
        PlayerId by = k_host_player;
        if (found != m_cars.end())
        {
            const auto rec = found->second.find(i);
            by = rec != found->second.end() ? rec->second : k_host_player;
        }
        if (by == k_no_player)
        {
            continue;
        }
        if (by == k_host_player)
        {
            out.host_keeps = true;
        }
        else if (std::find(out.clients.begin(), out.clients.end(), by) == out.clients.end())
        {
            out.clients.push_back(by);
        }
    }
    std::sort(out.clients.begin(), out.clients.end());
    if (out.clients.empty())
    {
        out.host_keeps = true;
    }
    return out;
}

} // namespace gsscoop::core
