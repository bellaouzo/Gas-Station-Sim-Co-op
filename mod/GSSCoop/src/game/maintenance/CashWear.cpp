#include "CashWear.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/MaterialOverrides.h"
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
const Prop<UObject*> k_belt{L"ConveyorBeltMID"};
const Prop<UObject*> k_scanner{L"ScannerMID"};
const LayoutTable k_layout{"register wear",
                           {{L"/Script/GSS2.CashShop", {&k_current, &k_max, &k_critical, &k_belt, &k_scanner}}}};

bool redraw(UObject* station, const core::RegisterWear& wear, bool dirtier)
{
    // The game passes true when a scan wears the register and false while the sponge cleans it. False
    // alone never drew new dirt on another machine (Joel's test, 2026-12-10).
    FunctionCall call(station, STR("DurabilityUpdate"));
    if (!call.set<bool>("DirtyEffect", dirtier) || !call.set<float>("CurrentCashDurability", wear.current) ||
        !call.set<float>("MaxCashDurability", wear.max))
    {
        return false;
    }
    return call.invoke();
}

} // namespace

bool check_wear_layout(std::string_view system)
{
    return check_layout(system, k_layout) && check_material_layout(system);
}

core::RegisterLook read_look(UObject* station)
{
    return core::RegisterLook{core::dirt_only(read_material(k_belt.object(station))),
                              core::dirt_only(read_material(k_scanner.object(station)))};
}

LookApplied apply_look(UObject* station, const core::RegisterLook& look)
{
    UObject* belt = k_belt.object(station);
    UObject* scanner = k_scanner.object(station);
    return LookApplied{apply_material(belt, look.belt) + apply_material(scanner, look.scanner), belt != nullptr,
                       scanner != nullptr};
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
    const auto was = k_current.get(station);
    out.written = k_current.set(station, wear.current) && (wear.max <= 0.f || k_max.set(station, wear.max)) &&
                  k_critical.set(station, wear.critical);
    if (!out.written)
    {
        return out;
    }
    const core::RegisterWear now = read_wear(station).value_or(wear);
    out.dirtier = was && now.current < *was - core::RegisterWearSync::k_step;
    out.redrawn = redraw(station, now, out.dirtier);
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
