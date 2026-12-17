#pragma once
// Reading and writing a register's (ACashShop) checkout totals in place, for RegisterTotalsShare. Game
// thread only.
#include "core/sync/RegisterTotalsSync.h"

#include <cstdint>
#include <optional>
#include <string_view>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// The counters and how many checkout times a register holds. The game only ever adds to these, so while
// they stay the same the times do too, and the register need not be read again.
struct CountsMark
{
    std::int32_t products{};
    std::int32_t scanned{};
    std::int32_t failed{};
    std::int32_t times{};
    bool operator==(const CountsMark&) const = default;
};

bool check_totals_layout(std::string_view system);
std::optional<CountsMark> read_mark(RC::Unreal::UObject* station);
std::optional<core::RegisterCounts> read_counts(RC::Unreal::UObject* station);

// Sets the three counters and refills AverageTimes with `checkouts` entries of the average, then has the
// minigame's text redrawn if it is open here.
bool write_totals(RC::Unreal::UObject* station, const core::RegisterTotalsMsg& totals);
// Host: sets the counters and appends the new checkout times.
bool write_counts(RC::Unreal::UObject* station, const core::RegisterCounts& counts);

} // namespace gsscoop::game
