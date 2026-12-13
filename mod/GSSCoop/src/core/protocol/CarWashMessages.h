#pragma once
// Car wash (docs/systems/maintenance.md, "Implemented: car wash"); part of the Message variant in Protocol.h.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// Far more than any pump's pressure; anything past it is garbage.
inline constexpr float k_max_wash_pressure = 1'000'000.f;

inline bool plausible_pressure(float v)
{
    return std::isfinite(v) && v >= 0.f && v <= k_max_wash_pressure;
}

// Host: the pump's water pressure (ACarWash.CurrentWaterPressure, CurrentMaximumWaterPressure), on change
// and to joiners. Unreliable while it keeps changing, and the last value once more reliable
// (core/sync/StreamSettle.h).
struct CarWashStateMsg
{
    static constexpr MsgType k_type = MsgType::CarWashState;
    static constexpr Direction k_dir = Direction::ToClient;
    float pressure{};
    float max_pressure{};
    std::uint32_t seq{}; // the host's count of these; an older one than the last seen is dropped

    static constexpr auto k_fields =
        std::tuple{&CarWashStateMsg::pressure, &CarWashStateMsg::max_pressure, &CarWashStateMsg::seq};
    bool valid() const { return plausible_pressure(pressure) && plausible_pressure(max_pressure); }
};

// Client: pressure its own washing used since the last report (ACarWash.PressureSinceLastSpawn) and how far
// its gauge fell meanwhile.
struct CarWashUsedMsg
{
    static constexpr MsgType k_type = MsgType::CarWashUsed;
    static constexpr Direction k_dir = Direction::ToHost;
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
    static constexpr Direction k_dir = Direction::ToClient;
    Vec3 station_pos;
    NetId vehicle{k_no_entity}; // k_no_entity = empty
    std::uint8_t flags{};
    std::uint8_t progress{};
    // The car's wash mesh look (AWashableCarMesh.CarColor and RandomCoatVal), which its washing material is
    // made from; a replica rolled its own.
    float red{};
    float green{};
    float blue{};
    float alpha{};
    float coat{};

    static constexpr auto k_fields =
        std::tuple{&CarWashCarMsg::station_pos, &CarWashCarMsg::vehicle, &CarWashCarMsg::flags,
                   &CarWashCarMsg::progress,    &CarWashCarMsg::red,     &CarWashCarMsg::green,
                   &CarWashCarMsg::blue,        &CarWashCarMsg::alpha,   &CarWashCarMsg::coat};
    bool valid() const
    {
        return plausible_pos(station_pos) && (flags & ~k_wash_flags) == 0 && progress <= k_wash_full &&
               std::isfinite(red) && std::isfinite(green) && std::isfinite(blue) && std::isfinite(alpha) &&
               std::isfinite(coat);
    }
};

// A point on a car's dirt texture that a spray hit, 0 to 1 each way.
struct WashPoint
{
    float u{};
    float v{};

    static constexpr auto k_fields = std::tuple{&WashPoint::u, &WashPoint::v};
    bool valid() const
    {
        return std::isfinite(u) && std::isfinite(v) && u >= -1.f && u <= 2.f && v >= -1.f && v <= 2.f;
    }
    bool operator==(const WashPoint&) const = default;
};

// ApplyBrushWashes draws point i with brush i, and has 10 brushes.
inline constexpr std::size_t k_max_stroke_points = 10;
inline constexpr std::size_t k_max_strokes = 48;

// One ApplyBrushWashes call of a pistol's spray, its points in the order the game passed them.
struct WashStroke
{
    std::vector<WashPoint> points;

    static constexpr auto k_fields = std::tuple{&WashStroke::points};
    bool valid() const
    {
        return !points.empty() && points.size() <= k_max_stroke_points &&
               std::all_of(points.begin(), points.end(), [](const WashPoint& p) { return p.valid(); });
    }
    bool operator==(const WashStroke&) const = default;
};

// The spray of the player holding a car wash pistol, as the game painted it into the car's dirt: a client
// sends its own to the host, which repeats it and passes it to the other players; the host sends its own to
// everyone. strength is the nozzle's WashingStrength the brushes were drawn with.
struct CarWashStrokesMsg
{
    static constexpr MsgType k_type = MsgType::CarWashStrokes;
    static constexpr Direction k_dir = Direction::Both;
    NetId vehicle{k_no_entity};
    float strength{};
    std::vector<WashStroke> strokes;

    static constexpr auto k_fields =
        std::tuple{&CarWashStrokesMsg::vehicle, &CarWashStrokesMsg::strength, &CarWashStrokesMsg::strokes};
    bool valid() const
    {
        return vehicle != k_no_entity && std::isfinite(strength) && strength >= 0.f && strength <= 1000.f &&
               !strokes.empty() && strokes.size() <= k_max_strokes &&
               std::all_of(strokes.begin(), strokes.end(), [](const WashStroke& s) { return s.valid(); });
    }
    bool operator==(const CarWashStrokesMsg&) const = default;
};

// Client: how far its own pistol washed a host car in a hand wash, in percent of the car's target.
struct CarWashProgressMsg
{
    static constexpr MsgType k_type = MsgType::CarWashProgress;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId vehicle{k_no_entity};
    std::uint8_t progress{};

    static constexpr auto k_fields = std::tuple{&CarWashProgressMsg::vehicle, &CarWashProgressMsg::progress};
    bool valid() const { return vehicle != k_no_entity && progress > 0 && progress <= k_wash_full; }
};

inline constexpr std::uint8_t k_pistol_held = 1;
inline constexpr std::uint8_t k_pistol_firing = 2;
inline constexpr std::uint8_t k_pistol_flags = k_pistol_held | k_pistol_firing;
// Far more than a pistol's ValidNozzles; anything past it is garbage.
inline constexpr std::uint8_t k_max_pistol_nozzles = 16;

// A car wash station's pistol while a player holds it: its world pose, whether it sprays and which nozzle
// (ACarWashPistol.NozzleIndex). flags 0 once it is back on the station. Like NozzlePose, the holder sends it
// to the host, which relays it to everyone else with sender set.
struct WashPistolMsg
{
    static constexpr MsgType k_type = MsgType::WashPistol;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    NetId station{k_no_entity};
    std::uint32_t seq{};
    double time{}; // sender clock, seconds
    std::uint8_t flags{};
    std::uint8_t nozzle{};
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields =
        std::tuple{&WashPistolMsg::sender, &WashPistolMsg::station, &WashPistolMsg::seq, &WashPistolMsg::time,
                   &WashPistolMsg::flags,  &WashPistolMsg::nozzle,  &WashPistolMsg::pos, &WashPistolMsg::rot};
    bool held() const { return (flags & k_pistol_held) != 0; }
    bool firing() const { return (flags & k_pistol_firing) != 0; }
    bool valid() const
    {
        return station != k_no_entity && seq != 0 && plausible_time(time) && (flags & ~k_pistol_flags) == 0 &&
               (held() || !firing()) && nozzle < k_max_pistol_nozzles && plausible_pos(pos) && finite_rot(rot);
    }
};

} // namespace gsscoop::core
