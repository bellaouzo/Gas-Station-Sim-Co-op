#include "UnlockPresets.h"

#include <algorithm>
#include <cctype>
#include <format>

namespace gsscoop::core
{
namespace
{

constexpr std::string_view k_stuff = "UnlockableGameplayStuff.";
constexpr std::string_view k_tabs = "UI.UnlockableWidgets.Tabs.";

struct BuildingTags
{
    std::string_view match; // lower case, found in the class name
    std::string_view upgrades;
    int levels; // Upgrades.<upgrades>.1 to .levels exist
    std::vector<std::string_view> stuff;
    std::vector<std::string_view> tabs;
};

const std::vector<BuildingTags>& building_tags()
{
    static const std::vector<BuildingTags> tags = {
        {"carwash", "CarWash", 2, {"CarWash", "Highlight.CarWashTrash"}, {}},
        {"garage", "Garage", 1, {"CarLifts"}, {"OrderCarParts"}},
        {"warehouse", "Warehouse", 1, {}, {}},
        {"gas_station", "GasStation", 5, {}, {}},
        {"gasstation", "GasStation", 5, {}, {}},
        {"busstop", "BusStop", 1, {}, {}},
        {"caravan", "EmpolyeeCaraven", 1, {}, {"Employees"}},
        {"toilet", "Toilet", 1, {}, {}},
        {"parkingspot", "ParkingSpot", 1, {}, {}},
    };
    return tags;
}

std::string lower(std::string_view text)
{
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string upgrade(std::string_view building, int level)
{
    return std::format("{}Upgrades.{}.{}", k_stuff, building, level);
}

void add_unique(std::vector<std::string>& list, std::string tag)
{
    if (std::find(list.begin(), list.end(), tag) == list.end())
    {
        list.push_back(std::move(tag));
    }
}

void merge(UnlockSet& into, const UnlockSet& from)
{
    for (const auto& t : from.gameplay)
    {
        add_unique(into.gameplay, t);
    }
    for (const auto& t : from.ui)
    {
        add_unique(into.ui, t);
    }
}

} // namespace

UnlockSet building_unlocks(std::string_view building_class, int level)
{
    UnlockSet out;
    const std::string name = lower(building_class);
    const auto it = std::find_if(building_tags().begin(), building_tags().end(),
                                 [&](const BuildingTags& b) { return name.find(b.match) != std::string::npos; });
    if (it == building_tags().end() || level <= 0)
    {
        return out;
    }
    for (int n = 1; n <= std::min(level, it->levels); ++n)
    {
        out.gameplay.push_back(upgrade(it->upgrades, n));
    }
    for (std::string_view s : it->stuff)
    {
        out.gameplay.push_back(std::string(k_stuff) + std::string(s));
    }
    for (std::string_view t : it->tabs)
    {
        out.ui.push_back(std::string(k_tabs) + std::string(t));
    }
    return out;
}

int building_top_level(std::string_view building_class, int max_actor_level)
{
    constexpr int k_gas_station_top = 5;
    const std::string name = lower(building_class);
    const bool gas_station =
        name.find("gas_station") != std::string::npos || name.find("gasstation") != std::string::npos;
    return gas_station ? std::max(max_actor_level, k_gas_station_top) : max_actor_level;
}

UnlockSet car_wash_unlocks()
{
    return building_unlocks("CarWash_Building_BP_C", 2);
}

UnlockSet garage_unlocks()
{
    return building_unlocks("Garage_BP_C", 1);
}

UnlockSet employee_unlocks()
{
    return building_unlocks("Caravan_Base_C", 1);
}

UnlockSet services_unlocks(std::string_view card)
{
    UnlockSet out;
    out.ui.push_back(std::string(k_tabs) + "Services");
    out.ui.push_back(std::string(k_tabs) + std::string(card));
    return out;
}

UnlockSet sewer_unlocks()
{
    UnlockSet out;
    for (std::string_view s : {"SewerDoor", "SewerManhole", "CarWashTrashSpawning", "Highlight.CarWashTrash"})
    {
        out.gameplay.push_back(std::string(k_stuff) + std::string(s));
    }
    return out;
}

UnlockSet digger_unlocks()
{
    return {{std::string(k_stuff) + "Digger"}, {}};
}

UnlockSet all_unlocks()
{
    UnlockSet out;
    for (const BuildingTags& b : building_tags())
    {
        merge(out, building_unlocks(b.match, b.levels));
    }
    for (std::string_view s : {"CashRegister", "TrashCans", "WarehouseDoor", "VIP", "Digger", "Computer", "Electricity",
                               "SewerDoor", "SewerManhole", "CarWashTrashSpawning", "Pickup.JerryCan",
                               "Pickup.LockPick", "Pickup.WarehouseKey", "ThrowOutProducts", "ThrowOutNonProducts"})
    {
        add_unique(out.gameplay, std::string(k_stuff) + std::string(s));
    }
    for (std::string_view t : {"Services", "OrderFuel", "OrderProducts", "OrderCarParts", "OrderIceCreams", "Garbage",
                               "Loan", "Managment", "VIP", "InDoorFeatures", "OutDoorFeatures", "IndoorDecoration",
                               "OutdoorDecoration", "InteractiveDecorations", "Landmarks", "StationPainting"})
    {
        add_unique(out.ui, std::string(k_tabs) + std::string(t));
    }
    for (std::string_view w :
         {"UI.UnlockableWidgets.TabHolder", "UI.UnlockableWidgets.Popularity", "UI.UnlockableWidgets.TrafficMeter"})
    {
        add_unique(out.ui, std::string(w));
    }
    return out;
}

} // namespace gsscoop::core
