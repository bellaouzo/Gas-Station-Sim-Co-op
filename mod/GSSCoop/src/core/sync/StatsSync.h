#pragma once
#include "core/protocol/StatMessages.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

enum class StatMerge : std::uint8_t
{
    Sum, // a running total: clients send what they added
    Max, // a record: clients send their new value, the host keeps the larger
};

struct CounterSpec
{
    std::string_view name; // the property, as dumped
    StatMerge merge;
};

// The station counters, in wire order (docs/systems/stats.md). The first five are on AGSSGameState, the
// last two on UEconomyTrackingSubsystem.
inline constexpr std::array<CounterSpec, 7> k_station_counters{{
    {"CashMoney", StatMerge::Sum},
    {"FuelEarnedMoney", StatMerge::Sum},
    {"FuelSpendMoney", StatMerge::Sum},
    {"GarageMoney", StatMerge::Sum},
    {"ThrowDistanceRecord", StatMerge::Max},
    {"TotalMoneyEarned", StatMerge::Sum},
    {"TotalMoneySpent", StatMerge::Sum},
}};
inline constexpr std::size_t k_game_state_counters = 5;
static_assert(k_station_counters.size() <= k_max_counter_id + 1);

using CounterReading = std::array<std::optional<float>, k_station_counters.size()>;

// The host's totals and each client's own changes to them. Polled, because the game changes most of
// these inside native code that no hook sees.
class StatsSync
{
  public:
    static constexpr float k_epsilon = 0.001f;
    static constexpr float k_max_change = 10'000'000.f;

    void reset();

    // Client: what changed by itself since the last known values. A counter's first reading is its baseline.
    std::vector<CounterValue> local_changes(const CounterReading& now);
    // Client: after writing the host's value, so the write isn't reported back.
    void set_known(std::uint8_t counter, float value);

    // Host: every readable total, if any changed since the last call that returned them.
    std::optional<std::vector<CounterValue>> host_changed(const CounterReading& now);
    // Host: the full set for a joiner.
    static std::vector<CounterValue> all(const CounterReading& now);

    // Host: a client's change, checked. Nothing for an unknown counter or a value no game action makes.
    static std::optional<float> merge(std::uint8_t counter, float current, float change);

  private:
    CounterReading m_known{};
    CounterReading m_sent{};
};

} // namespace gsscoop::core
