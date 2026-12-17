#include "SeatedPoses.h"

#include "ItemMotion.h"
#include "ToolHold.h"

#include <algorithm>
#include <utility>

namespace gsscoop::core
{
namespace
{

bool seated(const AiPose& p)
{
    return (p.flags & k_pose_in_vehicle) != 0;
}

} // namespace

void PoseIndex::build(const std::vector<AiPose>& poses)
{
    m_at.clear();
    for (std::size_t i = 0; i < poses.size(); ++i)
    {
        m_at.emplace_back(poses[i].id, i);
    }
    std::sort(m_at.begin(), m_at.end());
}

std::size_t PoseIndex::find(NetId id) const
{
    const auto it = std::lower_bound(m_at.begin(), m_at.end(), std::pair<NetId, std::size_t>{id, 0});
    return it != m_at.end() && it->first == id ? it->second : k_none;
}

Pose seat_in(const Pose& car, const Pose& rider)
{
    Pose seat;
    seat.pos = unrotate(car.rot, {rider.pos.x - car.pos.x, rider.pos.y - car.pos.y, rider.pos.z - car.pos.z});
    seat.rot = relative(car.rot, rider.rot);
    return seat;
}

Pose seat_in(const AiPose& car, const AiPose& rider)
{
    return seat_in(Pose{car.pos, car.rot, {}}, Pose{rider.pos, rider.rot, {}});
}

Pose rider_at(const Pose& car, const Pose& seat)
{
    const Vec3 off = rotate(car.rot, seat.pos);
    return Pose{{car.pos.x + off.x, car.pos.y + off.y, car.pos.z + off.z}, compose(car.rot, seat.rot), {}};
}

AiPose rider_at(const AiPose& car, NetId id, const Pose& seat, std::uint8_t flags)
{
    const Pose at = rider_at(Pose{car.pos, car.rot, {}}, seat);
    return AiPose{id, at.pos, at.rot, flags};
}

bool SeatSkip::note(NetId id, const Seat& seat)
{
    const auto had = m_seats.find(id);
    const bool known = had != m_seats.end() && had->second.car == seat.car;
    const bool new_flags = !known || had->second.flags != seat.flags;
    std::uint8_t repeats = known ? had->second.repeats : 0;
    if (known && !new_flags && repeats == 0 && seat.sent - had->second.sent < k_keepalive &&
        !pose_moved(seat.at.pos, seat.at.rot, had->second.at.pos, had->second.at.rot, k_move_cm, k_turn_deg))
    {
        return false;
    }
    if (new_flags)
    {
        repeats = k_flag_repeats;
    }
    else if (repeats > 0)
    {
        --repeats;
    }
    Seat& kept = m_seats[id];
    kept = seat;
    kept.repeats = repeats;
    return true;
}

AiTransformsMsg& SeatSkip::next_part(const AiTransformsMsg& msg, std::size_t& used)
{
    if (used == m_parts.size())
    {
        m_parts.emplace_back();
    }
    AiTransformsMsg& part = m_parts[used++];
    part.seq = msg.seq;
    part.time = msg.time;
    part.poses.clear();
    return part;
}

const std::vector<AiTransformsMsg>& SeatSkip::pack(const AiTransformsMsg& msg, const CarOf& car_of, double now)
{
    m_index.build(msg.poses);
    m_loose.clear();
    m_riders.clear();
    for (const AiPose& p : msg.poses)
    {
        const NetId car = seated(p) ? car_of(p.id) : k_no_entity;
        const std::size_t c = car != k_no_entity && car != p.id ? m_index.find(car) : PoseIndex::k_none;
        if (!seated(p))
        {
            m_seats.erase(p.id);
        }
        if (c == PoseIndex::k_none)
        {
            m_loose.push_back(&p);
            continue;
        }
        if (!note(p.id, Seat{car, seat_in(msg.poses[c], p), p.flags, now}))
        {
            ++m_skipped;
            continue;
        }
        m_riders.emplace_back(car, &p);
    }
    std::sort(m_riders.begin(), m_riders.end());
    const auto by_car = [](const std::pair<NetId, const AiPose*>& rider, NetId car) { return rider.first < car; };
    std::size_t used = 0;
    for (const AiPose* p : m_loose)
    {
        auto rider = std::lower_bound(m_riders.begin(), m_riders.end(), p->id, by_car);
        std::size_t group = 1;
        for (auto r = rider; r != m_riders.end() && r->first == p->id; ++r)
        {
            ++group;
        }
        if (used == 0 || m_parts[used - 1].poses.size() + group > k_max_poses_per_packet)
        {
            next_part(msg, used);
        }
        std::vector<AiPose>& out = m_parts[used - 1].poses;
        out.push_back(*p);
        for (; rider != m_riders.end() && rider->first == p->id; ++rider)
        {
            out.push_back(*rider->second);
        }
    }
    m_parts.resize(used);
    return m_parts;
}

std::size_t SeatSkip::take_skipped()
{
    return std::exchange(m_skipped, 0);
}

void SeatFollow::fill(AiTransformsMsg& msg, const CarOf& car_of)
{
    m_index.build(msg.poses);
    for (const AiPose& p : msg.poses)
    {
        if (!seated(p))
        {
            m_seats.erase(p.id);
            continue;
        }
        const NetId car = car_of(p.id);
        const std::size_t c = car != k_no_entity && car != p.id ? m_index.find(car) : PoseIndex::k_none;
        if (c != PoseIndex::k_none)
        {
            m_seats[p.id] = Seat{car, seat_in(msg.poses[c], p), p.flags};
        }
    }
    for (const auto& [id, seat] : m_seats)
    {
        const std::size_t c = m_index.find(seat.car);
        if (c == PoseIndex::k_none || m_index.find(id) != PoseIndex::k_none || car_of(id) != seat.car)
        {
            continue;
        }
        const AiPose car = msg.poses[c];
        msg.poses.push_back(rider_at(car, id, seat.at, seat.flags));
    }
}

} // namespace gsscoop::core
