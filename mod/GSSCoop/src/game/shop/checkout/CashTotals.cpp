#include "CashTotals.h"

#include "CashRegister.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <algorithm>
#include <cstring>
#include <Unreal/FMemory.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// Kept well under what the wire allows; only the average and the count show.
constexpr std::uint32_t k_max_written_times = 10'000;

const Prop<std::int32_t> k_products{L"TotalMinigameProducts"};
const Prop<std::int32_t> k_scanned{L"TotalMinigameScannedProducts"};
const Prop<std::int32_t> k_failed{L"TotalMinigameFailedProducts"};
const ArrayLayout k_times{L"AverageTimes", sizeof(float)};
const LayoutTable k_layout{"register totals",
                           {{L"/Script/GSS2.CashShop", {&k_products, &k_scanned, &k_failed, &k_times}}}};

bool write_times(UObject* station, const std::vector<float>& times)
{
    RawArray* arr = k_times.array(station);
    if (!arr)
    {
        return false;
    }
    const auto count = static_cast<std::int32_t>(times.size());
    if (arr->max < count)
    {
        if (!GMalloc || !*GMalloc)
        {
            return false;
        }
        // The engine's own allocator, since the engine frees and grows this array later.
        void* data = (*GMalloc)->Realloc(arr->data, static_cast<std::size_t>(count) * sizeof(float), 4);
        if (!data)
        {
            return false;
        }
        arr->data = static_cast<std::uint8_t*>(data);
        arr->max = count;
    }
    if (count > 0)
    {
        std::memcpy(arr->data, times.data(), times.size() * sizeof(float));
    }
    arr->num = count;
    return true;
}

bool write_counters(UObject* station, std::int32_t products, std::int32_t scanned, std::int32_t failed)
{
    return k_products.set(station, products) && k_scanned.set(station, scanned) && k_failed.set(station, failed);
}

// The minigame's events read the totals back and redraw its text; only worth it while it is open.
void redraw(UObject* station)
{
    if (!cash::minigame_active(station))
    {
        return;
    }
    FunctionCall(station, STR("UI_UpdateProductCounters")).invoke();
    FunctionCall(station, STR("UI_UpdateAverageTime")).invoke();
}

} // namespace

bool check_totals_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

std::optional<CountsMark> read_mark(UObject* station)
{
    const auto products = k_products.get(station);
    const auto scanned = k_scanned.get(station);
    const auto failed = k_failed.get(station);
    const RawArray* arr = k_times.array(station);
    if (!products || !scanned || !failed || !arr)
    {
        return std::nullopt;
    }
    return CountsMark{*products, *scanned, *failed, arr->num};
}

std::optional<core::RegisterCounts> read_counts(UObject* station)
{
    const auto products = k_products.get(station);
    const auto scanned = k_scanned.get(station);
    const auto failed = k_failed.get(station);
    const RawArray* arr = k_times.array(station);
    if (!products || !scanned || !failed || !arr || arr->num < 0 || (arr->num > 0 && !arr->data))
    {
        return std::nullopt;
    }
    core::RegisterCounts out{*products, *scanned, *failed, {}};
    out.times.resize(static_cast<std::size_t>(arr->num));
    if (arr->num > 0)
    {
        std::memcpy(out.times.data(), arr->data, out.times.size() * sizeof(float));
    }
    return out;
}

bool write_totals(UObject* station, const core::RegisterTotalsMsg& totals)
{
    const std::uint32_t count = std::min(totals.checkouts, k_max_written_times);
    if (!write_counters(station, totals.products, totals.scanned, totals.failed) ||
        !write_times(station, std::vector<float>(count, totals.average)))
    {
        return false;
    }
    redraw(station);
    return true;
}

bool write_counts(UObject* station, const core::RegisterCounts& counts)
{
    if (!write_counters(station, counts.products, counts.scanned, counts.failed) || !write_times(station, counts.times))
    {
        return false;
    }
    redraw(station);
    return true;
}

} // namespace gsscoop::game
