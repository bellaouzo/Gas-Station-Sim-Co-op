#pragma once
// Garage repairs (docs/systems/garage.md); part of the Message variant in Protocol.h.
#include "core/Types.h"
#include "MsgType.h"

#include <cstddef>
#include <cstdint>
#include <tuple>

namespace gsscoop::core
{

inline constexpr std::uint8_t k_garage_on_lift = 1; // the car sits on a car lift
inline constexpr std::uint8_t k_garage_lifted = 2;  // that lift is up
inline constexpr std::uint8_t k_garage_fixed = 4;   // the game counts the car as repaired (bVehicleWasFixed)
inline constexpr std::uint8_t k_garage_flags = k_garage_on_lift | k_garage_lifted | k_garage_fixed;
inline constexpr std::size_t k_max_car_parts = 64;
// Per part, in GarageCarMsg.parts: AVehiclePart.bIsBroken and bNeedsFixing (a repaired part keeps the second),
// and whether a player is in its repair minigame, so nobody else can start one.
inline constexpr std::uint8_t k_part_broken = 1;
inline constexpr std::uint8_t k_part_needs_fixing = 2;
inline constexpr std::uint8_t k_part_busy = 4;
inline constexpr std::uint8_t k_part_state = k_part_broken | k_part_needs_fixing;
inline constexpr std::uint8_t k_part_bits = k_part_state | k_part_busy;

// Host: a repair customer's car, on change and to joiners. `parts` has one byte of k_part_* bits per entry
// of the car's VehiclesParts, in order. `lift` is the lift it sits on, or k_no_entity.
struct GarageCarMsg
{
    static constexpr MsgType k_type = MsgType::GarageCar;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId vehicle{k_no_entity};
    NetId lift{k_no_entity};
    std::uint8_t flags{};
    Bytes parts;

    static constexpr auto k_fields =
        std::tuple{&GarageCarMsg::vehicle, &GarageCarMsg::lift, &GarageCarMsg::flags, &GarageCarMsg::parts};
    bool valid() const
    {
        if (vehicle == k_no_entity || (flags & ~k_garage_flags) != 0 || parts.size() > k_max_car_parts)
        {
            return false;
        }
        for (const std::uint8_t b : parts)
        {
            if ((b & ~k_part_bits) != 0)
            {
                return false;
            }
        }
        return ((flags & k_garage_on_lift) != 0) == (lift != k_no_entity);
    }
};

// Host: a host customer's car left the session (driven off or destroyed); clients drop its state.
struct GarageCarGoneMsg
{
    static constexpr MsgType k_type = MsgType::GarageCarGone;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId vehicle{k_no_entity};

    static constexpr auto k_fields = std::tuple{&GarageCarGoneMsg::vehicle};
    bool valid() const { return vehicle != k_no_entity; }
};

} // namespace gsscoop::core
