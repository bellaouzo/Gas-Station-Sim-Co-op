#pragma once
// Customers seated in their car (k_pose_in_vehicle) move with it, so while the car's pose goes out their
// own adds nothing. The host leaves it out as long as the customer sits where it sat, and the client puts it
// back from the car's pose and the seat it last heard.
#include "core/protocol/CustomerMessages.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <vector>

namespace gsscoop::core
{

// A customer's car, or k_no_entity for none.
using CarOf = std::function<NetId(NetId)>;

// Host.
class SeatSkip
{
  public:
    // Every seat goes out at least this often, so one lost packet can't leave a client without it.
    static constexpr double k_keepalive = 1.0;
    static constexpr float k_move_cm = 1.f;
    static constexpr float k_turn_deg = 1.f;

    // msg's poses less the seated customers that need not go, split into packets of at most
    // k_max_poses_per_packet with each seated customer in the same packet as its car.
    std::vector<AiTransformsMsg> pack(const AiTransformsMsg& msg, const CarOf& car_of, double now);
    void forget(NetId id) { m_seats.erase(id); }
    void clear() { m_seats.clear(); }
    // poses left out since the last call
    std::size_t take_skipped();

  private:
    struct Seat
    {
        NetId car{k_no_entity};
        Pose at; // in the car
        std::uint8_t flags{};
        double sent{};
    };

    std::map<NetId, Seat> m_seats;
    std::size_t m_skipped{};
};

// Client.
class SeatFollow
{
  public:
    // Adds to msg the pose of each seated customer whose car is in msg and who isn't.
    void fill(AiTransformsMsg& msg, const CarOf& car_of);
    void forget(NetId id) { m_seats.erase(id); }
    void clear() { m_seats.clear(); }

  private:
    struct Seat
    {
        NetId car{k_no_entity};
        Pose at;
        std::uint8_t flags{};
    };

    std::map<NetId, Seat> m_seats;
};

// Where rider sits in car, and the pose of a rider sitting there.
Pose seat_in(const AiPose& car, const AiPose& rider);
AiPose rider_at(const AiPose& car, NetId id, const Pose& seat, std::uint8_t flags);

} // namespace gsscoop::core
