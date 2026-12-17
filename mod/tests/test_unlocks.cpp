#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/UnlockSync.h"
#include "core/tools/UnlockPresets.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

bool has(const std::vector<std::string>& list, const std::string& tag)
{
    return std::find(list.begin(), list.end(), tag) != list.end();
}

} // namespace

TEST(unlocks_normalize_sorts_and_drops_red_dots_and_duplicates)
{
    const auto tags =
        normalize_unlocks({{"B", 1}, {"UI.RedDots.Computer", 2}, {"A", 0}, {"B", 0}, {"", 1}, {"None", 1}});
    CHECK_EQ(tags.size(), std::size_t{2});
    CHECK(tags[0] == (UnlockTag{"A", 0}));
    CHECK(tags[1] == (UnlockTag{"B", 1})); // the first one counts
    CHECK(synced_unlock_tag("UI.UnlockableWidgets.Tabs.Employees"));
    CHECK(!synced_unlock_tag("UI.RedDots.Tabs.Employees"));
}

TEST(unlocks_normalize_caps_the_list)
{
    std::vector<UnlockTag> many;
    for (int i = 0; i < 300; ++i)
    {
        many.push_back({"Tag." + std::to_string(1000 + i), 1});
    }
    CHECK_EQ(normalize_unlocks(many).size(), k_max_unlock_tags);
}

TEST(unlocks_client_changes_only_what_differs_from_the_host)
{
    const auto host = normalize_unlocks({{"A", 1}, {"B", 1}, {"C", 0}, {"D", 1}});
    const auto local = normalize_unlocks({{"A", 1}, {"B", 0}, {"C", 0}, {"E", 1}});
    const auto changes = unlock_changes(host, local);
    CHECK_EQ(changes.size(), std::size_t{2});
    CHECK(changes[0] == (UnlockTag{"B", 1})); // other state
    CHECK(changes[1] == (UnlockTag{"D", 1})); // missing here
    CHECK(unlock_changes(host, host).empty());
    CHECK_EQ(unlock_changes(host, {}).size(), host.size());
}

TEST(unlocks_host_sends_only_on_change)
{
    UnlockBroadcast b;
    const UnlockTagsMsg first{{{"A", 0}}, {{"UI.X", 1}}};
    CHECK(b.changed(first));
    CHECK(!b.changed(first));
    CHECK(b.last().has_value());
    CHECK(b.same(first));
    CHECK(!b.same(UnlockTagsMsg{{{"A", 1}}, {{"UI.X", 1}}}));
    CHECK(b.last()->gameplay[0].state == 0); // same() takes nothing
    CHECK(b.changed(UnlockTagsMsg{{{"A", 1}}, {{"UI.X", 1}}}));
    CHECK(b.changed(UnlockTagsMsg{{{"A", 1}}, {{"UI.X", 2}}}));
    b.reset();
    CHECK(!b.last().has_value());
    CHECK(!b.same(first));
    CHECK(b.changed(UnlockTagsMsg{{{"A", 1}}, {{"UI.X", 2}}}));
}

TEST(unlocks_message_checks_round_trip_and_direction)
{
    CHECK((UnlockTagsMsg{{{"A", k_stuff_unlocked}}, {{"UI.X", k_ui_unlocked}}}.valid()));
    CHECK(!(UnlockTagsMsg{{{"A", 2}}, {}}.valid())); // gameplay tags have no third state
    CHECK(!(UnlockTag{"", 1}.valid()));
    CHECK(!(UnlockTag{"A", 3}.valid()));

    const Message sent{UnlockTagsMsg{{{"UnlockableGameplayStuff.CarWash", k_stuff_unlocked}},
                                     {{"UI.UnlockableWidgets.Tabs.Employees", k_ui_locked}}}};
    const auto back = decode(encode(sent));
    CHECK(back.has_value() && std::holds_alternative<UnlockTagsMsg>(*back));
    const auto& got = std::get<UnlockTagsMsg>(*back);
    CHECK_EQ(got.gameplay.size(), std::size_t{1});
    CHECK(got.gameplay[0] == (UnlockTag{"UnlockableGameplayStuff.CarWash", k_stuff_unlocked}));
    CHECK(got.ui[0] == (UnlockTag{"UI.UnlockableWidgets.Tabs.Employees", k_ui_locked}));
    CHECK(direction_of(sent) == Direction::ToClient);

    // a bad state inside a list fails the whole message
    auto bytes = encode(Message{UnlockTagsMsg{{{"A", k_stuff_unlocked}}, {}}});
    bytes[bytes.size() - 2] = 7;
    CHECK(!decode(bytes).has_value());
}

TEST(unlocks_building_levels_give_their_upgrade_tags)
{
    const auto wash = building_unlocks("CarWash_Building_BP_C", 1);
    CHECK(has(wash.gameplay, "UnlockableGameplayStuff.CarWash"));
    CHECK(has(wash.gameplay, "UnlockableGameplayStuff.Upgrades.CarWash.1"));
    CHECK(!has(wash.gameplay, "UnlockableGameplayStuff.Upgrades.CarWash.2"));
    // only the levels the game has tags for
    const auto wash5 = building_unlocks("CarWash_Building_BP_C", 5);
    CHECK(has(wash5.gameplay, "UnlockableGameplayStuff.Upgrades.CarWash.2"));
    CHECK(!has(wash5.gameplay, "UnlockableGameplayStuff.Upgrades.CarWash.3"));

    const auto station = building_unlocks("Gas_Station_1_BP_C", 3);
    CHECK_EQ(station.gameplay.size(), std::size_t{3});
    CHECK(has(station.gameplay, "UnlockableGameplayStuff.Upgrades.GasStation.3"));
    CHECK(has(building_unlocks("WareHouse_C", 2).gameplay, "UnlockableGameplayStuff.Upgrades.Warehouse.1"));
    CHECK(building_unlocks("Garage_BP_C", 0).gameplay.empty());
    CHECK(building_unlocks("Airport_BP_C", 3).gameplay.empty());
}

TEST(unlocks_gas_station_tops_out_at_its_tech_tree_level)
{
    CHECK_EQ(building_top_level("Gas_Station_1_BP_C", 3), 5);
    CHECK_EQ(building_top_level("Gas_Station_1_BP_C", 7), 7);
    CHECK_EQ(building_top_level("CarWash_Building_BP_C", 5), 5);
    CHECK_EQ(building_top_level("WareHouse_C", 3), 3);
}

TEST(unlocks_tool_presets)
{
    const auto wash = car_wash_unlocks();
    CHECK(has(wash.gameplay, "UnlockableGameplayStuff.CarWash"));
    CHECK(has(wash.gameplay, "UnlockableGameplayStuff.Upgrades.CarWash.2"));

    const auto garage = garage_unlocks();
    CHECK(has(garage.gameplay, "UnlockableGameplayStuff.CarLifts"));
    CHECK(has(garage.gameplay, "UnlockableGameplayStuff.Upgrades.Garage.1"));
    CHECK(has(garage.ui, "UI.UnlockableWidgets.Tabs.OrderCarParts"));

    const auto staff = employee_unlocks();
    CHECK(has(staff.ui, "UI.UnlockableWidgets.Tabs.Employees"));
    CHECK(has(staff.gameplay, "UnlockableGameplayStuff.Upgrades.EmpolyeeCaraven.1"));

    const auto all = all_unlocks();
    for (const auto& t : wash.gameplay)
    {
        CHECK(has(all.gameplay, t));
    }
    CHECK(has(all.ui, "UI.UnlockableWidgets.Tabs.Employees"));
    CHECK(has(all.ui, "UI.UnlockableWidgets.TabHolder"));
    CHECK(has(all.gameplay, "UnlockableGameplayStuff.Pickup.LockPick"));
    CHECK(has(all.gameplay, "UnlockableGameplayStuff.Upgrades.GasStation.5"));
    CHECK(has(all.gameplay, "UnlockableGameplayStuff.CarWashTrashSpawning"));

    const auto painting = services_unlocks("StationPainting");
    CHECK(painting.gameplay.empty());
    CHECK(has(painting.ui, "UI.UnlockableWidgets.Tabs.Services"));
    CHECK(has(painting.ui, "UI.UnlockableWidgets.Tabs.StationPainting"));
    CHECK(has(services_unlocks("Loan").ui, "UI.UnlockableWidgets.Tabs.Loan"));

    const auto sewer = sewer_unlocks();
    CHECK(has(sewer.gameplay, "UnlockableGameplayStuff.SewerDoor"));
    CHECK(has(sewer.gameplay, "UnlockableGameplayStuff.SewerManhole"));
    CHECK(has(sewer.gameplay, "UnlockableGameplayStuff.CarWashTrashSpawning"));
    CHECK(has(digger_unlocks().gameplay, "UnlockableGameplayStuff.Digger"));
    for (const auto& t : sewer.gameplay)
    {
        CHECK(has(all.gameplay, t));
    }
    auto sorted = all.gameplay;
    std::sort(sorted.begin(), sorted.end());
    CHECK(std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end());
}
