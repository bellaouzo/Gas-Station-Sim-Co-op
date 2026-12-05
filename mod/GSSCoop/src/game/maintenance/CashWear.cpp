#include "CashWear.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"

#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Prop<float> k_current{L"CurrentDurability"};
const Prop<float> k_max{L"MaxDurability"};
const Prop<bool> k_critical{L"bDurabilityIsUnderCriticLevel"};
const LayoutTable k_layout{"register wear", {{L"/Script/GSS2.CashShop", {&k_current, &k_max, &k_critical}}}};

bool redraw(UObject* station, const core::RegisterWear& wear)
{
    // DirtyEffect=false is a guess: the wear and sponge calls carry no parameter values in any trace, and
    // the Blueprint may spawn a dirt effect for true.
    FunctionCall call(station, STR("DurabilityUpdate"));
    if (!call.set<bool>("DirtyEffect", false) || !call.set<float>("CurrentCashDurability", wear.current) ||
        !call.set<float>("MaxCashDurability", wear.max))
    {
        return false;
    }
    return call.invoke();
}

} // namespace

bool check_wear_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

std::optional<core::RegisterWear> read_wear(UObject* station)
{
    const auto current = k_current.get(station);
    const auto max = k_max.get(station);
    const auto critical = k_critical.get(station);
    if (!current || !max || !critical)
    {
        return std::nullopt;
    }
    return core::RegisterWear{*current, *max, *critical};
}

WearApplied apply_wear(UObject* station, const core::RegisterWear& wear)
{
    WearApplied out;
    const auto was_critical = k_critical.get(station);
    out.written = k_current.set(station, wear.current) && (wear.max <= 0.f || k_max.set(station, wear.max)) &&
                  k_critical.set(station, wear.critical);
    if (!out.written)
    {
        return out;
    }
    const core::RegisterWear now = read_wear(station).value_or(wear);
    out.redrawn = redraw(station, now);
    if (was_critical && *was_critical != wear.critical)
    {
        const wchar_t* event =
            wear.critical ? STR("BP_DurabilityDroppedBelowCriticVal") : STR("BP_DurabilityRoseOverCriticVal");
        FunctionCall call(station, event);
        if (call.invoke())
        {
            out.critical = wear.critical ? "BP_DurabilityDroppedBelowCriticVal" : "BP_DurabilityRoseOverCriticVal";
        }
    }
    return out;
}

} // namespace gsscoop::game
