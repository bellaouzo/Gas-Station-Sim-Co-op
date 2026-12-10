#pragma once
// The station fuel tanks (docs/systems/fuel.md); part of the Message variant in Protocol.h.
#include "Checks.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <tuple>

namespace gsscoop::core
{

// EFuelMagazine: GAS_STATION = 0, AIRPORT = 1
inline constexpr std::uint8_t k_fuel_magazine_count = 2;

inline bool plausible_tank_delta(float delta)
{
    return std::isfinite(delta) && std::fabs(delta) >= 0.01f && std::fabs(delta) <= k_max_litres;
}

// The host's tank. Sent when it changes (at most twice a second) and to a player who joins.
struct TankLevelMsg
{
    static constexpr MsgType k_type = MsgType::TankLevel;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint8_t magazine{};
    float level{};
    float capacity{};

    static constexpr auto k_fields = std::tuple{&TankLevelMsg::magazine, &TankLevelMsg::level, &TankLevelMsg::capacity};
    bool valid() const
    {
        return magazine < k_fuel_magazine_count && plausible_litres(level) && plausible_litres(capacity);
    }
};

// Fuel a client's own game added to or took from its tank since the last report.
struct TankDeltaMsg
{
    static constexpr MsgType k_type = MsgType::TankDelta;
    static constexpr Direction k_dir = Direction::ToHost;
    std::uint8_t magazine{};
    float delta{};

    static constexpr auto k_fields = std::tuple{&TankDeltaMsg::magazine, &TankDeltaMsg::delta};
    bool valid() const { return magazine < k_fuel_magazine_count && plausible_tank_delta(delta); }
};

// Fuel a client ordered, taken out of its own pending fuel; the host's tanker brings it.
struct FuelOrderMsg
{
    static constexpr MsgType k_type = MsgType::FuelOrder;
    static constexpr Direction k_dir = Direction::ToHost;
    std::uint8_t magazine{};
    float litres{};

    static constexpr auto k_fields = std::tuple{&FuelOrderMsg::magazine, &FuelOrderMsg::litres};
    bool valid() const { return magazine < k_fuel_magazine_count && plausible_tank_delta(litres) && litres > 0.f; }
};

inline constexpr std::uint8_t k_hose_out = 1;     // the nozzle is in the station tank, the hose drawn to it
inline constexpr std::uint8_t k_hose_pouring = 2; // fuel is flowing; the pour sound plays
inline constexpr std::uint8_t k_hose_gone = 4;    // the tanker is gone
inline constexpr std::uint8_t k_hose_flags = 7;

// The host's tanker hose. Tanker is the car's id from CustomerSpawn. Target is what the host's
// UsePistol got: the actor the nozzle went to (class path and place); empty with the hose stowed.
// Sound and sound_pos are the host's SpawnPouringSound arguments while pouring. Sent on every change
// and to joiners.
struct TankerHoseMsg
{
    static constexpr MsgType k_type = MsgType::TankerHose;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId tanker{k_no_entity};
    std::uint8_t flags{};
    std::string target;
    Vec3 target_pos;
    std::string sound;
    Vec3 sound_pos;

    static constexpr auto k_fields =
        std::tuple{&TankerHoseMsg::tanker,     &TankerHoseMsg::flags, &TankerHoseMsg::target,
                   &TankerHoseMsg::target_pos, &TankerHoseMsg::sound, &TankerHoseMsg::sound_pos};
    bool valid() const
    {
        return tanker != k_no_entity && flags <= k_hose_flags && target.size() <= 512 && sound.size() <= 512 &&
               plausible_pos(target_pos) && plausible_pos(sound_pos);
    }
};

} // namespace gsscoop::core
