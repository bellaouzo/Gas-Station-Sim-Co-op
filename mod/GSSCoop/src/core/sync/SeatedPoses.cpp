#include "SeatedPoses.h"

#include "ItemMotion.h"
#include "ToolHold.h"

#include <utility>

namespace gsscoop::core
{
namespace
{

bool seated(const AiPose& p)
{
    return (p.flags & k_pose_in_vehicle) != 0;
}

std::map<NetId, std::size_t> index_of(const std::vector<AiPose>& poses)
{
    std::map<NetId, std::size_t> at;
    for (std::size_t i = 0; i < poses.size(); ++i)
    {
        at.emplace(poses[i].id, i);
    }
    return at;
}

} // namespace

Pose seat_in(const AiPose& car, const AiPose& rider)
{
    Pose seat;
    seat.pos = unrotate(car.rot, {rider.pos.x - car.pos.x, rider.pos.y - car.pos.y, rider.pos.z - car.pos.z});
    seat.rot = relative(car.rot, rider.rot);
    return seat;
}

AiPose rider_at(const AiPose& car, NetId id, const Pose& seat, std::uint8_t flags)
{
    const Vec3 off = rotate(car.rot, seat.pos);
    return AiPose{id, {car.pos.x + off.x, car.pos.y + off.y, car.pos.z + off.z}, compose(car.rot, seat.rot), flags};
}

std::vector<AiTransformsMsg> SeatSkip::pack(const AiTransformsMsg& msg, const CarOf& car_of, double now)
{
    const auto at = index_of(msg.poses);
    std::vector<const AiPose*> loose;
    std::map<NetId, std::vector<const AiPose*>> riders; // by car
    for (const AiPose& p : msg.poses)
    {
        const NetId car = seated(p) ? car_of(p.id) : k_no_entity;
        const auto c = car != k_no_entity && car != p.id ? at.find(car) : at.end();
        if (!seated(p))
        {
            m_seats.erase(p.id);
        }
        if (c == at.end())
        {
            loose.push_back(&p);
            continue;
        }
        const Seat seat{car, seat_in(msg.poses[c->second], p), p.flags, now};
        const auto had = m_seats.find(p.id);
        if (had != m_seats.end() && had->second.car == car && had->second.flags == p.flags &&
            now - had->second.sent < k_keepalive &&
            !pose_moved(seat.at.pos, seat.at.rot, had->second.at.pos, had->second.at.rot, k_move_cm, k_turn_deg))
        {
            ++m_skipped;
            continue;
        }
        m_seats[p.id] = seat;
        riders[car].push_back(&p);
    }
    std::vector<AiTransformsMsg> parts;
    for (const AiPose* p : loose)
    {
        const auto r = riders.find(p->id);
        const std::size_t group = 1 + (r != riders.end() ? r->second.size() : 0);
        if (parts.empty() || parts.back().poses.size() + group > k_max_poses_per_packet)
        {
            parts.push_back(AiTransformsMsg{msg.seq, msg.time, {}});
        }
        parts.back().poses.push_back(*p);
        if (r != riders.end())
        {
            for (const AiPose* rider : r->second)
            {
                parts.back().poses.push_back(*rider);
            }
        }
    }
    return parts;
}

std::size_t SeatSkip::take_skipped()
{
    return std::exchange(m_skipped, 0);
}

void SeatFollow::fill(AiTransformsMsg& msg, const CarOf& car_of)
{
    const auto at = index_of(msg.poses);
    for (const AiPose& p : msg.poses)
    {
        if (!seated(p))
        {
            m_seats.erase(p.id);
            continue;
        }
        const NetId car = car_of(p.id);
        const auto c = car != k_no_entity && car != p.id ? at.find(car) : at.end();
        if (c != at.end())
        {
            m_seats[p.id] = Seat{car, seat_in(msg.poses[c->second], p), p.flags};
        }
    }
    for (const auto& [id, seat] : m_seats)
    {
        const auto c = at.find(seat.car);
        if (c == at.end() || at.contains(id) || car_of(id) != seat.car)
        {
            continue;
        }
        const AiPose car = msg.poses[c->second];
        msg.poses.push_back(rider_at(car, id, seat.at, seat.flags));
    }
}

} // namespace gsscoop::core
