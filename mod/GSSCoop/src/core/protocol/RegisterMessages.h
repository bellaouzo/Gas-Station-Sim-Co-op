#pragma once
// Register wear (docs/systems/maintenance.md, "Implemented: register wear"); part of the Message variant.
#include "core/Types.h"
#include "MaterialParams.h"
#include "MsgType.h"

#include <cmath>
#include <tuple>

namespace gsscoop::core
{

// Far more than any register's durability; anything past it is garbage.
inline constexpr float k_max_register_durability = 1'000'000.f;

// The overrides the game set on a register's ConveyorBeltMID and ScannerMID, where its dirt is drawn.
// The game sets them natively as it wears the register, so they are copied from the machine that did.
struct RegisterLook
{
    MaterialLook belt;
    MaterialLook scanner;

    static constexpr auto k_fields = std::tuple{&RegisterLook::belt, &RegisterLook::scanner};
    bool empty() const { return belt.empty() && scanner.empty(); }
    bool valid() const { return belt.valid() && scanner.valid(); }
};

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
    RegisterLook look;

    static constexpr auto k_fields =
        std::tuple{&RegisterWearMsg::station, &RegisterWearMsg::current, &RegisterWearMsg::max,
                   &RegisterWearMsg::critical, &RegisterWearMsg::look};
    bool valid() const
    {
        return station != k_no_entity && std::isfinite(current) && std::isfinite(max) && current >= 0.f &&
               current <= k_max_register_durability && max >= 0.f && max <= k_max_register_durability && look.valid();
    }
};

// Client: what its own game did to a register since the last report (its scans wear it, the sponge
// cleans it), and the critical flag and look its game ended on.
struct RegisterWornMsg
{
    static constexpr MsgType k_type = MsgType::RegisterWorn;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId station{k_no_entity};
    float delta{};
    bool critical{};
    RegisterLook look;

    static constexpr auto k_fields = std::tuple{&RegisterWornMsg::station, &RegisterWornMsg::delta,
                                                &RegisterWornMsg::critical, &RegisterWornMsg::look};
    bool valid() const
    {
        return station != k_no_entity && std::isfinite(delta) && delta != 0.f &&
               std::fabs(delta) <= k_max_register_durability && look.valid();
    }
};

} // namespace gsscoop::core
