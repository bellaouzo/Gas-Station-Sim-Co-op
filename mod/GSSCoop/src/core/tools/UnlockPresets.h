#pragma once
// The unlock tags behind the Host tools unlock rows. Names as the game's saves spell them.
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

struct UnlockSet
{
    std::vector<std::string> gameplay; // set to EUnlockableGameplayStuffState::UNLOCKED
    std::vector<std::string> ui;       // set to EUnlockableUIState::UNLOCKED
};

// What a building raised to level normally has: its UnlockableGameplayStuff.Upgrades.<Building>.N tags up to
// level (only the ones the game has), and for the car wash and garage the tag their stations check. Empty
// for a building the mod knows no tags for.
UnlockSet building_unlocks(std::string_view building_class, int level);

// The highest level a building reaches. The tech tree takes the gas station to 5 (TA_GasStation_01 to 04, quest
// 77), past its MaxActorLevel of 3; other buildings stop at their MaxActorLevel.
int building_top_level(std::string_view building_class, int max_actor_level);

// The car wash station, lever and pistol, as at car wash level 2.
UnlockSet car_wash_unlocks();
// The workshop at level 1: its upgrade tag, the car lifts and the car parts tab.
UnlockSet garage_unlocks();
// The PC Employees tab and the employee caravan.
UnlockSet employee_unlocks();
// The PC Services tab with one of its cards: "StationPainting", "Garbage" or "Loan". The painting card also
// needs the gas station at level 5, which no tag gives.
UnlockSet services_unlocks(std::string_view card);
// The sewer doors and manhole, and the car wash pump trash with its highlight (quests 69 to 72).
UnlockSet sewer_unlocks();
// Rudy, the digger (quest 5).
UnlockSet digger_unlocks();
// Every feature tag known from the saves: the buildings, tools, pickups and PC tabs.
UnlockSet all_unlocks();

} // namespace gsscoop::core
