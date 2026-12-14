#pragma once
// Players riding along in a player vehicle someone else drives (docs/systems/vehicles.md, "Riding along"). The
// game has no passenger seats, so a rider stands at a spot beside the driver. The host decides who rides where.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/VehicleMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace gsscoop::core
{

// A player asks to get on (or off) a vehicle; the entity is the vehicle, args from encode_ride_ask. An
// accepted get-on answers with the seat, a refused one with a RideRefusal.
inline constexpr ActionId k_action_ride = 204;

Bytes encode_ride_ask(bool on);
std::optional<bool> decode_ride_ask(std::span<const std::uint8_t> args);

enum class RideRefusal : std::uint8_t
{
    None,
    NoDriver,  // nobody drives it, so the player can get in the normal way
    IsDriver,  // the player drives it
    Full,      // every seat is taken
    NoVehicle, // the host has no such vehicle
};

const char* ride_refusal_text(RideRefusal refusal);

struct RideBoard
{
    RideRefusal refusal{RideRefusal::None};
    std::uint8_t seat{};
    bool changed{};
};

// The host's table decides; a client's mirrors the host's RideSeats.
class RideTable
{
  public:
    // Host. A player who rides another vehicle moves over; one who already rides this one keeps the seat.
    RideBoard board(PlayerId player, NetId vehicle, PlayerId driver, bool vehicle_known);
    // True if the player rode something.
    bool leave(PlayerId player);
    // A vehicle that is gone drops its riders; true if it had any.
    bool drop_vehicle(NetId vehicle);
    // A rider who now drives the vehicle no longer rides it; true if one did.
    bool settle(NetId vehicle, PlayerId driver);
    // Client. True when it differs from what the table held.
    bool assign(const std::vector<RideSeat>& rides);

    std::optional<RideSeat> ride_of(PlayerId player) const;
    const std::vector<RideSeat>& rides() const { return m_rides; }
    std::vector<NetId> vehicles() const;
    bool empty() const { return m_rides.empty(); }
    void clear() { m_rides.clear(); }

  private:
    std::vector<RideSeat> m_rides; // ordered by vehicle, then seat
};

// Where a rider's feet go, in the vehicle's frame: on the digger's tracks beside the cab, seat 0 on the left and
// seat 1 on the right. From Digger_BP's components: the cab lies between the front and back lights (x 45 and
// -65) and is about 56 cm to each side, the fuel cap sits 81 cm out at 105 cm high, and the shovel dust is at
// 26 cm, so the vehicle's origin is about at the ground. How high the tracks are is a guess.
Vec3 ride_spot(std::uint8_t seat);
// Where a rider who gets off is put, in the vehicle's frame: further out on the same side.
Vec3 ride_exit(std::uint8_t seat);
inline constexpr float k_ride_forward = -10.f;
inline constexpr float k_ride_side = 95.f;
inline constexpr float k_ride_height = 90.f;
inline constexpr float k_ride_step_out = 90.f;

// What the local player wants: on or off, sent once each, answered by the host's table. While getting off the
// rider stays off even if the table still says otherwise, and the ask is sent again until the table agrees.
class RideWish
{
  public:
    static constexpr double k_retry = 2.0;

    void ask_on(NetId vehicle);
    void ask_off(NetId vehicle);
    // The ask to send now, if any: the vehicle and whether to get on.
    struct Ask
    {
        NetId vehicle{k_no_entity};
        bool on{};
    };
    std::optional<Ask> take(double now);
    // The host answered the last ask (or it timed out).
    void answered();
    // The table's ride for the local player, each time it may have changed.
    void heard(const std::optional<RideSeat>& mine);
    bool waiting_on() const { return m_pending && m_pending->on; }
    bool leaving() const { return m_leaving != k_no_entity; }
    void clear() { *this = RideWish{}; }

  private:
    std::optional<Ask> m_pending; // not sent yet, or sent and not answered
    bool m_sent{};
    double m_sent_at{};
    NetId m_leaving{k_no_entity};
};

} // namespace gsscoop::core
