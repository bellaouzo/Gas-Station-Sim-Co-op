#pragma once
// Register wear (docs/systems/maintenance.md, "Implemented: register wear"); part of the Message variant.
#include "core/Types.h"
#include "MaterialParams.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <tuple>
#include <vector>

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
// on change and to joiners. Unreliable while it keeps changing (the sponge), and the last value once more
// reliable (core/sync/StreamSettle.h).
struct RegisterWearMsg
{
    static constexpr MsgType k_type = MsgType::RegisterWear;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId station{k_no_entity};
    float current{};
    float max{};
    bool critical{};
    RegisterLook look;
    std::uint32_t seq{}; // the host's count of these; an older one than the last seen for the station is dropped

    static constexpr auto k_fields =
        std::tuple{&RegisterWearMsg::station,  &RegisterWearMsg::current, &RegisterWearMsg::max,
                   &RegisterWearMsg::critical, &RegisterWearMsg::look,    &RegisterWearMsg::seq};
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

inline constexpr std::int32_t k_max_register_count = 10'000'000;
inline constexpr std::uint32_t k_max_register_checkouts = 100'000;
inline constexpr float k_max_scan_time = 100'000.f; // seconds per product

inline bool valid_scan_time(float t)
{
    return std::isfinite(t) && t >= 0.f && t <= k_max_scan_time;
}

// Host: a register's checkout totals, shown at the bottom left of its minigame (ACashShop
// TotalMinigameProducts, TotalMinigameScannedProducts, TotalMinigameFailedProducts) and the average of
// AverageTimes, one entry per finished checkout, with its length. On change and to joiners.
struct RegisterTotalsMsg
{
    static constexpr MsgType k_type = MsgType::RegisterTotals;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId station{k_no_entity};
    std::int32_t products{};
    std::int32_t scanned{};
    std::int32_t failed{};
    std::uint32_t checkouts{};
    float average{};

    static constexpr auto k_fields =
        std::tuple{&RegisterTotalsMsg::station, &RegisterTotalsMsg::products,  &RegisterTotalsMsg::scanned,
                   &RegisterTotalsMsg::failed,  &RegisterTotalsMsg::checkouts, &RegisterTotalsMsg::average};
    bool valid() const
    {
        const auto count_ok = [](std::int32_t n) { return n >= 0 && n <= k_max_register_count; };
        return station != k_no_entity && count_ok(products) && count_ok(scanned) && count_ok(failed) &&
               checkouts <= k_max_register_checkouts && valid_scan_time(average);
    }
};

// Client: what its own checkouts added to a register's totals since the last report, and the time per
// product of each checkout it finished.
struct RegisterCountedMsg
{
    static constexpr MsgType k_type = MsgType::RegisterCounted;
    static constexpr Direction k_dir = Direction::ToHost;
    static constexpr std::size_t k_max_times = 32;
    NetId station{k_no_entity};
    std::int32_t products{};
    std::int32_t scanned{};
    std::int32_t failed{};
    std::vector<float> times;

    static constexpr auto k_fields =
        std::tuple{&RegisterCountedMsg::station, &RegisterCountedMsg::products, &RegisterCountedMsg::scanned,
                   &RegisterCountedMsg::failed, &RegisterCountedMsg::times};
    bool valid() const
    {
        const auto delta_ok = [](std::int32_t n) { return n >= 0 && n <= k_max_register_count; };
        if (station == k_no_entity || !delta_ok(products) || !delta_ok(scanned) || !delta_ok(failed) ||
            times.size() > k_max_times)
        {
            return false;
        }
        for (const float t : times)
        {
            if (!valid_scan_time(t))
            {
                return false;
            }
        }
        return products != 0 || scanned != 0 || failed != 0 || !times.empty();
    }
};

} // namespace gsscoop::core
