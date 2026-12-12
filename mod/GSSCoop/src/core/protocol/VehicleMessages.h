#pragma once
// Player-driven vehicles and the dunes Rudy digs (docs/systems/vehicles.md); part of the Message variant in
// Protocol.h.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <tuple>

namespace gsscoop::core
{

inline constexpr std::uint8_t k_drive_moving = 1;  // driven, or still rolling after; the last pose has it clear
inline constexpr std::uint8_t k_drive_full = 2;    // the digger's bucket holds sand
inline constexpr std::uint8_t k_drive_seated = 4;  // the sender sits in it; cleared on the pose sent as they get out
inline constexpr std::uint8_t k_drive_pouring = 8; // the digger plays its pour-out montage (bPlayingEmptyingMontage)
inline constexpr std::uint8_t k_drive_flags = k_drive_moving | k_drive_full | k_drive_seated | k_drive_pouring;
inline constexpr float k_max_vehicle_value = 1'000'000.f;

inline bool plausible_vehicle_value(float v)
{
    return std::isfinite(v) && std::fabs(v) <= k_max_vehicle_value;
}

// The vehicle a player drives, sent by that player while it moves and once more when it stops. The host
// relays it to everyone else with sender set.
struct VehiclePoseMsg
{
    static constexpr MsgType k_type = MsgType::VehiclePose;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    NetId vehicle{k_no_entity};
    std::uint32_t seq{};
    double time{}; // sender clock, seconds
    std::uint8_t flags{};
    Vec3 pos;
    Rot3 rot;
    float hold{};        // ADigger.CurrentHoldDistance, which poses the bucket arm
    float target_hold{}; // ADigger.TargetHoldDistance
    float forward{};     // APlayerVehicle.ForwardAxisValue
    float right{};       // APlayerVehicle.InputAxisMoveRight
    float fuel{};        // the vehicle inventory's CurrentFuelCapacity
    float overheat{};    // APlayerVehicle.CurrentOverheat

    static constexpr auto k_fields = std::tuple{
        &VehiclePoseMsg::sender,      &VehiclePoseMsg::vehicle, &VehiclePoseMsg::seq,   &VehiclePoseMsg::time,
        &VehiclePoseMsg::flags,       &VehiclePoseMsg::pos,     &VehiclePoseMsg::rot,   &VehiclePoseMsg::hold,
        &VehiclePoseMsg::target_hold, &VehiclePoseMsg::forward, &VehiclePoseMsg::right, &VehiclePoseMsg::fuel,
        &VehiclePoseMsg::overheat};
    bool valid() const
    {
        return vehicle != k_no_entity && seq != 0 && (flags & ~k_drive_flags) == 0 && plausible_time(time) &&
               plausible_pos(pos) && finite_rot(rot) && plausible_vehicle_value(hold) &&
               plausible_vehicle_value(target_hold) && plausible_vehicle_value(forward) &&
               plausible_vehicle_value(right) && plausible_vehicle_value(fuel) && plausible_vehicle_value(overheat);
    }
};

// The host's fuel in a player vehicle's tank (its ItemInventory). Sent when it changes and to joiners.
struct VehicleFuelMsg
{
    static constexpr MsgType k_type = MsgType::VehicleFuel;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId vehicle{k_no_entity};
    float level{};
    float capacity{};

    static constexpr auto k_fields =
        std::tuple{&VehicleFuelMsg::vehicle, &VehicleFuelMsg::level, &VehicleFuelMsg::capacity};
    bool valid() const { return vehicle != k_no_entity && plausible_litres(level) && plausible_litres(capacity); }
};

// Fuel a client's own game added to or took from a player vehicle since its last report: driving, a jerry
// can poured in.
struct VehicleFuelDeltaMsg
{
    static constexpr MsgType k_type = MsgType::VehicleFuelDelta;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId vehicle{k_no_entity};
    float delta{};

    static constexpr auto k_fields = std::tuple{&VehicleFuelDeltaMsg::vehicle, &VehicleFuelDeltaMsg::delta};
    bool valid() const
    {
        return vehicle != k_no_entity && std::isfinite(delta) && std::fabs(delta) >= 0.001f &&
               std::fabs(delta) <= k_max_litres;
    }
};

inline constexpr std::int32_t k_max_dune_stage = 1000;

// A sand dune's stage after digging. A client sends its own dig to the host; the host applies it and sends
// it to everyone else, and every dune's stage to a joining player.
struct DuneStageMsg
{
    static constexpr MsgType k_type = MsgType::DuneStage;
    static constexpr Direction k_dir = Direction::Both;
    NetId dune{k_no_entity};
    std::int32_t stage{};

    static constexpr auto k_fields = std::tuple{&DuneStageMsg::dune, &DuneStageMsg::stage};
    bool valid() const { return dune != k_no_entity && stage >= 0 && stage <= k_max_dune_stage; }
};

} // namespace gsscoop::core
