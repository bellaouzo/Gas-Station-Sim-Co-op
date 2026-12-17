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
#include <utility>
#include <vector>

namespace gsscoop::core
{

// A customer's car, or k_no_entity for none.
using CarOf = std::function<NetId(NetId)>;

// Where each id sits in a list of poses. Kept between messages, so building it allocates nothing.
class PoseIndex
{
  public:
    static constexpr std::size_t k_none = static_cast<std::size_t>(-1);

    void build(const std::vector<AiPose>& poses);
    // The first pose with this id, or k_none.
    std::size_t find(NetId id) const;

  private:
    std::vector<std::pair<NetId, std::size_t>> m_at;
};

// Host.
class SeatSkip
{
  public:
    // Every seat goes out at least this often, so one lost packet can't leave a client without it.
    static constexpr double k_keepalive = 1.0;
    static constexpr float k_move_cm = 1.f;
    static constexpr float k_turn_deg = 1.f;
    // A seat with new flags goes out this many more times: the packets are unreliable, and a client that
    // missed the one with the change would show the old flags until the keepalive.
    static constexpr std::uint8_t k_flag_repeats = 2;

    // msg's poses less the seated customers that need not go, split into packets of at most
    // k_max_poses_per_packet with each seated customer in the same packet as its car. The result is
    // valid until the next call.
    const std::vector<AiTransformsMsg>& pack(const AiTransformsMsg& msg, const CarOf& car_of, double now);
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
        std::uint8_t repeats{};
    };

    // True if the seat has to go out; records it when it does.
    bool note(NetId id, const Seat& seat);
    AiTransformsMsg& next_part(const AiTransformsMsg& msg, std::size_t& used);

    std::map<NetId, Seat> m_seats;
    std::size_t m_skipped{};
    PoseIndex m_index;
    std::vector<const AiPose*> m_loose;
    std::vector<std::pair<NetId, const AiPose*>> m_riders; // by car
    std::vector<AiTransformsMsg> m_parts;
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
    PoseIndex m_index;
};

// Where rider sits in car, and the pose of a rider sitting there.
Pose seat_in(const Pose& car, const Pose& rider);
Pose seat_in(const AiPose& car, const AiPose& rider);
Pose rider_at(const Pose& car, const Pose& seat);
AiPose rider_at(const AiPose& car, NetId id, const Pose& seat, std::uint8_t flags);

} // namespace gsscoop::core
