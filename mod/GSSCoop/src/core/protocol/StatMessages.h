#pragma once
// Station stats (docs/systems/stats.md); part of the Message variant.
#include "core/Types.h"
#include "MsgType.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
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

// The PC economy charts: one entry per day and yield type, keyed "<day>_<yield>" by the game.
inline constexpr std::size_t k_max_chart_key = 32;
inline constexpr std::size_t k_chart_part_size = 16384;
inline constexpr std::uint8_t k_max_chart_parts = 64;
inline constexpr std::size_t k_max_chart_days = 4096;

// The key goes into map export text in quotes, so nothing that would need escaping there.
inline bool valid_chart_key(std::string_view key)
{
    if (key.empty() || key.size() > k_max_chart_key)
    {
        return false;
    }
    return std::ranges::all_of(
        key, [](char c) { return c > ' ' && c < 0x7F && c != '"' && c != '\\' && c != '(' && c != ')' && c != ','; });
}

// Host: one chart entry as Unreal export text, in parts of at most k_chart_part_size bytes sent in order.
struct EconomyDayMsg
{
    static constexpr MsgType k_type = MsgType::EconomyDay;
    static constexpr Direction k_dir = Direction::ToClient;
    std::string key;
    std::uint8_t part{};
    bool last{};
    Bytes text;

    static constexpr auto k_fields =
        std::tuple{&EconomyDayMsg::key, &EconomyDayMsg::part, &EconomyDayMsg::last, &EconomyDayMsg::text};
    bool valid() const { return valid_chart_key(key) && part < k_max_chart_parts && text.size() <= k_chart_part_size; }
};

// Host: every key of its chart in its own order; to joiners and when a key comes or goes.
struct EconomyDayKeysMsg
{
    static constexpr MsgType k_type = MsgType::EconomyDayKeys;
    static constexpr Direction k_dir = Direction::ToClient;
    LongList<std::string> keys;

    static constexpr auto k_fields = std::tuple{&EconomyDayKeysMsg::keys};
    bool valid() const
    {
        if (keys.size() > k_max_chart_days || !std::ranges::all_of(keys, valid_chart_key))
        {
            return false;
        }
        std::vector<std::string_view> sorted(keys.begin(), keys.end());
        std::ranges::sort(sorted);
        return std::ranges::adjacent_find(sorted) == sorted.end();
    }
};

// Client: what its own game added to one chart entry, as the entry's export text with each sum replaced by
// how much it grew (core/sync/ChartAdds.h), in parts like EconomyDayMsg.
struct EconomyAddMsg
{
    static constexpr MsgType k_type = MsgType::EconomyAdd;
    static constexpr Direction k_dir = Direction::ToHost;
    std::string key;
    std::uint8_t part{};
    bool last{};
    Bytes text;

    static constexpr auto k_fields =
        std::tuple{&EconomyAddMsg::key, &EconomyAddMsg::part, &EconomyAddMsg::last, &EconomyAddMsg::text};
    bool valid() const { return valid_chart_key(key) && part < k_max_chart_parts && text.size() <= k_chart_part_size; }
};

} // namespace gsscoop::core
