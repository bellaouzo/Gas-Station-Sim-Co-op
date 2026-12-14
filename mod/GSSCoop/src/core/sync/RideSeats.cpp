#include "RideSeats.h"

#include <algorithm>
#include <tuple>
#include <utility>

namespace gsscoop::core
{
namespace
{

bool before(const RideSeat& a, const RideSeat& b)
{
    return std::tie(a.vehicle, a.seat) < std::tie(b.vehicle, b.seat);
}

float side_of(std::uint8_t seat)
{
    return seat == 0 ? -1.f : 1.f; // Unreal's y points right
}

} // namespace

Bytes encode_ride_ask(bool on)
{
    return Bytes{static_cast<std::uint8_t>(on ? 1 : 0)};
}

std::optional<bool> decode_ride_ask(std::span<const std::uint8_t> args)
{
    if (args.size() != 1 || args[0] > 1)
    {
        return std::nullopt;
    }
    return args[0] == 1;
}

const char* ride_refusal_text(RideRefusal refusal)
{
    switch (refusal)
    {
    case RideRefusal::None:
        return "on board";
    case RideRefusal::NoDriver:
        return "nobody drives it";
    case RideRefusal::IsDriver:
        return "they drive it";
    case RideRefusal::Full:
        return "every seat is taken";
    case RideRefusal::NoVehicle:
        return "the host has no such vehicle";
    }
    return "unknown";
}

RideBoard RideTable::board(PlayerId player, NetId vehicle, PlayerId driver, bool vehicle_known)
{
    if (!vehicle_known || vehicle == k_no_entity)
    {
        return {RideRefusal::NoVehicle};
    }
    if (driver == k_no_player)
    {
        return {RideRefusal::NoDriver};
    }
    if (driver == player)
    {
        return {RideRefusal::IsDriver};
    }
    if (const auto mine = ride_of(player); mine && mine->vehicle == vehicle)
    {
        return {RideRefusal::None, mine->seat, false};
    }
    for (std::uint8_t seat = 0; seat < k_ride_seats; ++seat)
    {
        const bool taken = std::any_of(m_rides.begin(), m_rides.end(),
                                       [&](const RideSeat& r) { return r.vehicle == vehicle && r.seat == seat; });
        if (taken)
        {
            continue;
        }
        leave(player);
        const RideSeat ride{vehicle, seat, player};
        m_rides.insert(std::upper_bound(m_rides.begin(), m_rides.end(), ride, before), ride);
        return {RideRefusal::None, seat, true};
    }
    return {RideRefusal::Full};
}

bool RideTable::leave(PlayerId player)
{
    return std::erase_if(m_rides, [&](const RideSeat& r) { return r.player == player; }) > 0;
}

bool RideTable::drop_vehicle(NetId vehicle)
{
    return std::erase_if(m_rides, [&](const RideSeat& r) { return r.vehicle == vehicle; }) > 0;
}

bool RideTable::settle(NetId vehicle, PlayerId driver)
{
    return driver != k_no_player &&
           std::erase_if(m_rides, [&](const RideSeat& r) { return r.vehicle == vehicle && r.player == driver; }) > 0;
}

bool RideTable::assign(const std::vector<RideSeat>& rides)
{
    std::vector<RideSeat> sorted = rides;
    std::sort(sorted.begin(), sorted.end(), before);
    if (sorted == m_rides)
    {
        return false;
    }
    m_rides = std::move(sorted);
    return true;
}

std::optional<RideSeat> RideTable::ride_of(PlayerId player) const
{
    const auto it = std::find_if(m_rides.begin(), m_rides.end(), [&](const RideSeat& r) { return r.player == player; });
    return it == m_rides.end() ? std::nullopt : std::optional<RideSeat>(*it);
}

std::vector<NetId> RideTable::vehicles() const
{
    std::vector<NetId> out;
    for (const RideSeat& r : m_rides)
    {
        if (out.empty() || out.back() != r.vehicle)
        {
            out.push_back(r.vehicle);
        }
    }
    return out;
}

Vec3 ride_spot(std::uint8_t seat)
{
    return {k_ride_forward, side_of(seat) * k_ride_side, k_ride_height};
}

Vec3 ride_exit(std::uint8_t seat)
{
    return {k_ride_forward, side_of(seat) * (k_ride_side + k_ride_step_out), k_ride_height};
}

void RideWish::ask_on(NetId vehicle)
{
    m_pending = Ask{vehicle, true};
    m_sent = false;
    m_leaving = k_no_entity;
}

void RideWish::ask_off(NetId vehicle)
{
    m_pending = Ask{vehicle, false};
    m_sent = false;
    m_leaving = vehicle;
}

std::optional<RideWish::Ask> RideWish::take(double now)
{
    if (!m_pending && leaving() && now - m_sent_at >= k_retry)
    {
        m_pending = Ask{m_leaving, false};
        m_sent = false;
    }
    if (!m_pending || m_sent)
    {
        return std::nullopt;
    }
    m_sent = true;
    m_sent_at = now;
    return m_pending;
}

void RideWish::answered()
{
    m_pending.reset();
    m_sent = false;
}

void RideWish::heard(const std::optional<RideSeat>& mine)
{
    if (leaving() && (!mine || mine->vehicle != m_leaving))
    {
        m_leaving = k_no_entity;
    }
}

} // namespace gsscoop::core
