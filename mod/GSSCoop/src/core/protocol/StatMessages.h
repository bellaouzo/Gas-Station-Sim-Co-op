#pragma once
// Station stats (docs/systems/stats.md); part of the Message variant.
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// Counters in the order of k_station_counters (core/sync/StatsSync.h).
inline constexpr std::uint8_t k_max_counter_id = 31;
// EGSS_Stat::MAX (GSS2_enums.hpp)
inline constexpr std::uint8_t k_stat_count = 27;
inline constexpr float k_max_stat_add = 1'000'000.f;

struct CounterValue
{
    std::uint8_t counter{};
    float value{};

    static constexpr auto k_fields = std::tuple{&CounterValue::counter, &CounterValue::value};
    bool valid() const { return counter <= k_max_counter_id && std::isfinite(value); }
};

inline bool valid_counters(const std::vector<CounterValue>& values)
{
    std::uint32_t seen = 0;
    for (const auto& v : values)
    {
        if (!v.valid())
        {
            return false;
        }
        const std::uint32_t bit = 1u << (v.counter & 31u);
        if (seen & bit)
        {
            return false;
        }
        seen |= bit;
    }
    return true;
}

// Host: its station totals, when one changes and to joiners.
struct StationTotalsMsg
{
    static constexpr MsgType k_type = MsgType::StationTotals;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<CounterValue> totals;

    static constexpr auto k_fields = std::tuple{&StationTotalsMsg::totals};
    bool valid() const { return valid_counters(totals); }
};

// Client: what its own game changed. A delta for summed counters, the new value for records.
struct StationChangesMsg
{
    static constexpr MsgType k_type = MsgType::StationChanges;
    static constexpr Direction k_dir = Direction::ToHost;
    std::vector<CounterValue> changes;

    static constexpr auto k_fields = std::tuple{&StationChangesMsg::changes};
    bool valid() const { return !changes.empty() && valid_counters(changes); }
};

inline bool valid_stat_add(std::uint8_t stat, float amount)
{
    return stat < k_stat_count && std::isfinite(amount) && amount != 0.f && std::fabs(amount) <= k_max_stat_add;
}

// Client: a StatKeeper:AddValue its own game made (EGSS_Stat, amount).
struct StatAddedMsg
{
    static constexpr MsgType k_type = MsgType::StatAdded;
    static constexpr Direction k_dir = Direction::ToHost;
    std::uint8_t stat{};
    float amount{};

    static constexpr auto k_fields = std::tuple{&StatAddedMsg::stat, &StatAddedMsg::amount};
    bool valid() const { return valid_stat_add(stat, amount); }
};

// Host: a stat its game added while applying a serve this client made, for the client's own StatKeeper.
struct StatCreditMsg
{
    static constexpr MsgType k_type = MsgType::StatCredit;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint8_t stat{};
    float amount{};

    static constexpr auto k_fields = std::tuple{&StatCreditMsg::stat, &StatCreditMsg::amount};
    bool valid() const { return valid_stat_add(stat, amount); }
};

} // namespace gsscoop::core
