#pragma once
// Register wear (docs/systems/maintenance.md, "Implemented: register wear"); part of the Message variant.
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <tuple>

namespace gsscoop::core
{

// Far more than any register's durability; anything past it is garbage.
inline constexpr float k_max_register_durability = 1'000'000.f;

// Host: a register's durability (ACashShop.CurrentDurability, MaxDurability, bDurabilityIsUnderCriticLevel),
// on change and to joiners.
struct RegisterWearMsg
{
    static constexpr MsgType k_type = MsgType::RegisterWear;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId station{k_no_entity};
    float current{};
    float max{};
    bool critical{};

    static constexpr auto k_fields = std::tuple{&RegisterWearMsg::station, &RegisterWearMsg::current,
                                                &RegisterWearMsg::max, &RegisterWearMsg::critical};
    bool valid() const
    {
        return station != k_no_entity && std::isfinite(current) && std::isfinite(max) && current >= 0.f &&
               current <= k_max_register_durability && max >= 0.f && max <= k_max_register_durability;
    }
};

// Client: what its own game did to a register since the last report (its scans wear it, the sponge
// cleans it), and the critical flag its game ended on.
struct RegisterWornMsg
{
    static constexpr MsgType k_type = MsgType::RegisterWorn;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId station{k_no_entity};
    float delta{};
    bool critical{};

    static constexpr auto k_fields =
        std::tuple{&RegisterWornMsg::station, &RegisterWornMsg::delta, &RegisterWornMsg::critical};
    bool valid() const
    {
        return station != k_no_entity && std::isfinite(delta) && delta != 0.f &&
               std::fabs(delta) <= k_max_register_durability;
    }
};

} // namespace gsscoop::core
