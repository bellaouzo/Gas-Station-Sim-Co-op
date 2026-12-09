#pragma once
// Car wash (docs/systems/maintenance.md, "Implemented: car wash"); part of the Message variant in Protocol.h.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <tuple>

namespace gsscoop::core
{

// Far more than any pump's pressure; anything past it is garbage.
inline constexpr float k_max_wash_pressure = 1'000'000.f;

inline bool plausible_pressure(float v)
{
    return std::isfinite(v) && v >= 0.f && v <= k_max_wash_pressure;
}

// Host: the pump's water pressure (ACarWash.CurrentWaterPressure, CurrentMaximumWaterPressure), on change
// and to joiners.
struct CarWashStateMsg
{
    static constexpr MsgType k_type = MsgType::CarWashState;
    float pressure{};
    float max_pressure{};

    static constexpr auto k_fields = std::tuple{&CarWashStateMsg::pressure, &CarWashStateMsg::max_pressure};
    bool valid() const { return plausible_pressure(pressure) && plausible_pressure(max_pressure); }
};

// Client: pressure its own washing used since the last report (ACarWash.PressureSinceLastSpawn) and how far
// its gauge fell meanwhile.
struct CarWashUsedMsg
{
    static constexpr MsgType k_type = MsgType::CarWashUsed;
    float used{};
    float drop{};

    static constexpr auto k_fields = std::tuple{&CarWashUsedMsg::used, &CarWashUsedMsg::drop};
    bool valid() const { return plausible_pressure(used) && plausible_pressure(drop) && (used > 0.f || drop > 0.f); }
};

inline constexpr std::uint8_t k_wash_automatic = 1; // the station is in automatic mode
inline constexpr std::uint8_t k_wash_done = 2;      // the host's game finished washing this car
inline constexpr std::uint8_t k_wash_flags = k_wash_automatic | k_wash_done;
inline constexpr std::uint8_t k_wash_full = 100;

// Host: the customer car in a wash station (ACarWashStation.CurrentVehicle), its wash progress in percent of
// the car's target, on change and to joiners. The station is the one nearest station_pos.
struct CarWashCarMsg
{
    static constexpr MsgType k_type = MsgType::CarWashCar;
    Vec3 station_pos;
    NetId vehicle{k_no_entity}; // k_no_entity = empty
    std::uint8_t flags{};
    std::uint8_t progress{};

    static constexpr auto k_fields = std::tuple{&CarWashCarMsg::station_pos, &CarWashCarMsg::vehicle,
                                                &CarWashCarMsg::flags, &CarWashCarMsg::progress};
    bool valid() const { return plausible_pos(station_pos) && (flags & ~k_wash_flags) == 0 && progress <= k_wash_full; }
};

// Client: how far its own pistol washed a host car in a hand wash, in percent of the car's target.
struct CarWashProgressMsg
{
    static constexpr MsgType k_type = MsgType::CarWashProgress;
    NetId vehicle{k_no_entity};
    std::uint8_t progress{};

    static constexpr auto k_fields = std::tuple{&CarWashProgressMsg::vehicle, &CarWashProgressMsg::progress};
    bool valid() const { return vehicle != k_no_entity && progress > 0 && progress <= k_wash_full; }
};

} // namespace gsscoop::core
