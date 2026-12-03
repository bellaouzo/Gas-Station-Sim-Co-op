#include "MirrorTables.h"

#include "game/engine/Log.h"

namespace gsscoop::game
{
namespace
{

using platform::Config;

// docs/systems/fuel.md: the sell prices live on the traffic subsystem.
constexpr FieldEntry k_fields[] = {
    {"fuel sell prices", Target::Singleton, L"TrafficManagerSubsystem", "FuelSellPrices", 1.0, nullptr,
     &Config::test_mirror_fuel_price},
    // docs/systems/customers.md: popularity is the host's; clients keep their save's value otherwise.
    // The live value is on the renown object; GSSGameState.HappyAmount is no longer updated.
    {"popularity", Target::Singleton, L"RenownPopularity", "RenownProgress,RenownLevel", 1.0, nullptr,
     &Config::test_mirror_popularity},
};

// docs/systems/fuel.md: clients apply the host's price by calling SetFuelSellPrice themselves. The
// instigator is an object in the host's world that may not exist on the client.
constexpr CallEntry k_calls[] = {
    {"/Script/GSS2.TrafficManagerSubsystem:SetFuelSellPrice", Target::Singleton, false, "ActionInstigator",
     &Config::test_replay_fuel_price},
};

} // namespace

std::span<const FieldEntry> field_entries()
{
    return k_fields;
}

std::span<const CallEntry> call_entries()
{
    return k_calls;
}

bool entry_on(const platform::Config& config, bool table_on, ConfigSwitch gate)
{
    return table_on && (!gate || config.*gate);
}

std::wstring class_of_path(std::string_view function_path)
{
    const auto colon = function_path.find(':');
    const std::string_view owner = function_path.substr(0, colon);
    const auto dot = owner.rfind('.');
    return widen(dot == std::string_view::npos ? owner : owner.substr(dot + 1));
}

} // namespace gsscoop::game
