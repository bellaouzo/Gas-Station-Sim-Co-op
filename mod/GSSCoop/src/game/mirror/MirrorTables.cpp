#include "MirrorTables.h"

#include "game/engine/Log.h"

namespace gsscoop::game
{
namespace
{

// docs/systems/fuel.md: the sell prices live on the traffic subsystem.
constexpr FieldEntry k_fields[] = {
    {"fuel sell prices", Target::Singleton, L"TrafficManagerSubsystem", "FuelSellPrices", 1.0, nullptr, nullptr,
     nullptr},
    // docs/systems/customers.md: popularity is the host's; clients keep their save's value otherwise.
    // The live value is on the renown object; GSSGameState.HappyAmount is no longer updated. Writing it doesn't
    // redraw the HUD. UpdateHappyAngry with a count of 0 changes nothing but sends the HUD the current value.
    {"popularity", Target::Singleton, L"RenownPopularity", "RenownProgress,RenownLevel", 1.0,
     L"/Script/GSS2.GSSGameState:UpdateHappyAngry", nullptr, "/Script/GSS2.GSSGameState:UpdateHappyAngry"},
    // docs/systems/workers.md: the host's shift. Only the native hour tick sets it, and that is blocked on
    // clients. Nothing in Blueprint reads it; the schedule widgets refresh from the game clock.
    {"current shift", Target::Singleton, L"ShiftsManager", "CurrentShift", 1.0, nullptr, nullptr, nullptr},
    // docs/systems/workers.md: what the schedule rows and cards show of each worker. These live on the pawn,
    // not on its UEmployeeShift. The widgets redraw every game minute, so no update function. Energy has no
    // field and goes through WorkerStats.
    {"worker stats", Target::Workers, L"Employee_Base_C",
     "CurrentMoneyEarned,TotalMoneyEarnedForSelf,TotalMoneyEarnedForPlayer,TotalWorkTime,TotalBreakTime,LeftCooldown,"
     "PremiumCooldown,TotalHappy,TotalAngry,EmployeeSkills",
     2.0, nullptr, nullptr, nullptr},
    // docs/systems/workers.md: the hire tab builds its cards from this list when it opens.
    {"worker offers", Target::Singleton, L"Event_NewEmployee_C", "CurrentEmployee", 1.0, nullptr, nullptr, nullptr},
    // docs/systems/building.md: owned extra features (the automatic valve). The fuel wheel and the tanker's task
    // ask CheckIfFeatureOwned when they run, so nothing needs a redraw.
    {"unlocked features", Target::Singleton, L"GSSGameState", "UnlockedFeatures", 2.0, nullptr,
     &platform::Config::share_building, nullptr},
    // docs/systems/unlocks.md: tools the quests have opened for sale (UnblockItem). PC_Tool:CheckIsItemUnlocked
    // shows a card locked while its entry here is false, and reads it each time the Tools tab is built.
    {"tool unlocks", Target::Singleton, L"GSSGameState", "KeyItems", 2.0, nullptr, nullptr, nullptr},
};

// docs/systems/fuel.md: clients apply the host's price by calling SetFuelSellPrice themselves. The
// instigator is an object in the host's world that may not exist on the client.
constexpr CallEntry k_calls[] = {
    {"/Script/GSS2.TrafficManagerSubsystem:SetFuelSellPrice", Target::Singleton, false, "ActionInstigator", nullptr},
    // docs/systems/customers.md: the icon of the products a customer couldn't find, over its head.
    {"/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:CustomerProductNotFound", Target::Customers, false,
     "", &platform::Config::share_customers},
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
