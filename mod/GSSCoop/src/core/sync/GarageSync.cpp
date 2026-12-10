#include "GarageSync.h"

#include <algorithm>
#include <format>

namespace gsscoop::core
{

GarageCarMsg garage_msg(NetId vehicle, const GarageCar& car)
{
    return GarageCarMsg{vehicle, car.lift, car.flags, car.parts};
}

std::string garage_car_text(const GarageCar& car)
{
    const auto broken =
        std::count_if(car.parts.begin(), car.parts.end(), [](std::uint8_t p) { return (p & k_part_broken) != 0; });
    std::string text = std::format("{} of {} parts broken", broken, car.parts.size());
    const auto busy =
        std::count_if(car.parts.begin(), car.parts.end(), [](std::uint8_t p) { return (p & k_part_busy) != 0; });
    if (busy > 0)
    {
        text += std::format(", {} being repaired", busy);
    }
    if (car.flags & k_garage_on_lift)
    {
        text += std::format(", on lift {} ({})", car.lift, car.flags & k_garage_lifted ? "up" : "down");
    }
    if (car.flags & k_garage_fixed)
    {
        text += ", repaired";
    }
    return text;
}

std::optional<GarageCarMsg> GarageHost::observe(NetId vehicle, const GarageCar& car)
{
    auto [it, added] = m_sent.try_emplace(vehicle, car);
    if (!added && it->second == car)
    {
        return std::nullopt;
    }
    it->second = car;
    return garage_msg(vehicle, car);
}

std::vector<NetId> GarageHost::keep_only(const std::set<NetId>& live)
{
    std::vector<NetId> gone;
    for (auto it = m_sent.begin(); it != m_sent.end();)
    {
        if (live.contains(it->first))
        {
            ++it;
            continue;
        }
        gone.push_back(it->first);
        it = m_sent.erase(it);
    }
    return gone;
}

std::vector<GarageCarMsg> GarageHost::snapshot() const
{
    std::vector<GarageCarMsg> out;
    for (const auto& [id, car] : m_sent)
    {
        out.push_back(garage_msg(id, car));
    }
    return out;
}

const GarageCar* GarageHost::find(NetId vehicle) const
{
    const auto it = m_sent.find(vehicle);
    return it == m_sent.end() ? nullptr : &it->second;
}

bool GarageFixers::set(PlayerId player, NetId vehicle, std::uint8_t part)
{
    if (part == k_no_part)
    {
        return m_by_player.erase(player) > 0;
    }
    const auto it = m_by_player.find(player);
    if (it != m_by_player.end() && it->second == std::pair{vehicle, part})
    {
        return false;
    }
    m_by_player[player] = {vehicle, part};
    return true;
}

void GarageFixers::drop_player(PlayerId player)
{
    m_by_player.erase(player);
}

void GarageFixers::drop_vehicle(NetId vehicle)
{
    std::erase_if(m_by_player, [&](const auto& e) { return e.second.first == vehicle; });
}

std::set<std::size_t> GarageFixers::parts(NetId vehicle) const
{
    std::set<std::size_t> out;
    for (const auto& [player, fixing] : m_by_player)
    {
        if (fixing.first == vehicle)
        {
            out.insert(fixing.second);
        }
    }
    return out;
}

void mark_busy(Bytes& parts, const std::set<std::size_t>& busy)
{
    for (const std::size_t i : busy)
    {
        if (i < parts.size())
        {
            parts[i] |= k_part_busy;
        }
    }
}

void GarageClient::on_msg(const GarageCarMsg& msg)
{
    Car& car = m_cars[msg.vehicle];
    car.host = GarageCar{msg.lift, msg.flags, msg.parts};
    car.busy.clear();
    for (std::size_t i = 0; i < car.host.parts.size(); ++i)
    {
        if (car.host.parts[i] & k_part_busy)
        {
            car.busy.insert(i);
        }
        car.host.parts[i] &= k_part_state;
    }
    // The host's answer to a report: a part it now has fixed is no longer waited for.
    std::erase_if(car.pending,
                  [&](std::size_t part) { return part >= msg.parts.size() || (msg.parts[part] & k_part_broken) == 0; });
}

void GarageClient::on_gone(NetId vehicle)
{
    m_cars.erase(vehicle);
}

GaragePlan GarageClient::plan(NetId vehicle, EntityHandle replica, const Bytes& local)
{
    GaragePlan out;
    const auto it = m_cars.find(vehicle);
    if (it == m_cars.end())
    {
        return out;
    }
    Car& car = it->second;
    if (car.replica != replica || car.known.size() != local.size())
    {
        // A new replica: what it shows now is its own roll, not a fix by this player.
        car.replica = replica;
        car.known = local;
        car.pending.clear();
    }
    out.size_mismatch = local.size() != car.host.parts.size();
    const std::size_t n = std::min(local.size(), car.host.parts.size());
    for (std::size_t i = 0; i < n; ++i)
    {
        const std::uint8_t host = car.host.parts[i];
        const bool was_broken = (car.known[i] & k_part_broken) != 0;
        const bool now_broken = (local[i] & k_part_broken) != 0;
        if (was_broken && !now_broken && (host & k_part_broken) != 0 && !car.pending.contains(i))
        {
            car.pending.insert(i);
            out.report.push_back(i);
        }
        car.known[i] = local[i];
        if (car.pending.contains(i) || local[i] == host)
        {
            continue;
        }
        out.set.push_back(GaragePlan::Set{i, host});
        car.known[i] = host;
    }
    return out;
}

void GarageClient::report_done(NetId vehicle, std::size_t part, bool accepted)
{
    const auto it = m_cars.find(vehicle);
    if (it == m_cars.end())
    {
        return;
    }
    if (!accepted)
    {
        it->second.pending.erase(part);
    }
}

const GarageCar* GarageClient::host(NetId vehicle) const
{
    const auto it = m_cars.find(vehicle);
    return it == m_cars.end() ? nullptr : &it->second.host;
}

std::set<std::size_t> GarageClient::busy(NetId vehicle) const
{
    const auto it = m_cars.find(vehicle);
    return it == m_cars.end() ? std::set<std::size_t>{} : it->second.busy;
}

std::vector<NetId> GarageClient::vehicles() const
{
    std::vector<NetId> out;
    for (const auto& [id, car] : m_cars)
    {
        out.push_back(id);
    }
    return out;
}

} // namespace gsscoop::core
