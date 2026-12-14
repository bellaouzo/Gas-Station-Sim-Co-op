#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/LevelSet.h"

#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

LevelReading loaded(const std::string& package, bool visible = true)
{
    return LevelReading{package, StreamState{true, visible}};
}

LevelReading unloaded(const std::string& package)
{
    return LevelReading{package, StreamState{false, false}};
}

} // namespace

TEST(level_set_counts_base_game_levels_only)
{
    CHECK(counts_in_level_set("/Game/Maps/Sublevels/GasStation_Levels/GasStation_lvl2"));
    CHECK(counts_in_level_set("/Game/Maps/Sublevels/Decoration/Decoration_Front_Old_Cars_01"));
    CHECK(counts_in_level_set("/game/maps/sublevels/Warehouse_lvl1"));
    // DLC plugins mount outside /Game
    CHECK(!counts_in_level_set("/DLC006_CarJunkyard/Maps/Junkyard_CarCrusher"));
    CHECK(!counts_in_level_set("/DLC001_Customization/Maps/CustomizationRoofs/Roof_01"));
    CHECK(!counts_in_level_set("Garage_lvl1"));
    CHECK(!counts_in_level_set(""));
}

TEST(level_set_leaves_out_quest_zones_and_cutscenes)
{
    CHECK(!counts_in_level_set("/Game/Maps/MainGame_Quest_01"));
    CHECK(!counts_in_level_set("/Game/Quests/MainQuestLine/Quest_69_FindSewerEntrance/MainGame_Quest_69"));
    CHECK(!counts_in_level_set("/Game/Maps/AirStrip_Quest_26"));
    CHECK(!counts_in_level_set("/Game/Maps/Sublevels/Sequencer/Biker_Sequencer"));
    CHECK(!counts_in_level_set("/Game/Maps/Sublevels/Sequencer/Uncle_Sequencer"));
    CHECK(!counts_in_level_set("/Game/Sequencers/Intro_Sequencer"));
    CHECK(!counts_in_level_set("/Game/Sequencers/Outro/Outro_Seq"));
    CHECK(!counts_in_level_set("/Game/Sequencers/Karol_Renders"));
    CHECK(!counts_in_level_set("/Game/Maps/Sublevels/Prologue_Basketball_Destroyed"));
    CHECK(!counts_in_level_set("/Game/Maps/Upgrade/UpgradeLevel"));
    // only the short name is matched, not a folder that happens to say "quest"
    CHECK(counts_in_level_set("/Game/Quests/Props/BikerDecals"));
}

TEST(level_set_keeps_loaded_counted_levels_sorted)
{
    const auto set =
        level_set({loaded("/Game/Maps/Sublevels/Warehouse_lvl1"), unloaded("/Game/Maps/Sublevels/Parking_1"),
                   loaded("/Game/Maps/Sublevels/Roof_GableWood_Level_2", false), loaded("/Game/Maps/MainGame_Quest_01"),
                   loaded("/DLC008_RVCamp/Maps/BBQ"), loaded("/Game/Maps/Sublevels/garage_lvl1"),
                   loaded("/Game/Other/Garage_lvl1")});
    CHECK_EQ(set.size(), std::size_t{3});
    if (set.size() == 3)
    {
        CHECK_EQ(set[0].level, std::string("garage_lvl1"));
        CHECK_EQ(set[1].level, std::string("Roof_GableWood_Level_2"));
        CHECK(!set[1].visible);
        CHECK_EQ(set[2].level, std::string("Warehouse_lvl1"));
        CHECK(set[2].visible);
    }
    CHECK(level_set({}).empty());
}

TEST(digest_levels_sees_a_level_or_its_visibility)
{
    const auto base = level_set({loaded("/Game/A/Toilet_1"), loaded("/Game/A/Parking_1", false)});
    const std::uint32_t h = digest_levels(base);
    // the order readings come in and the name's case don't matter
    CHECK_EQ(h, digest_levels(level_set({loaded("/Game/B/parking_1", false), loaded("/Game/B/TOILET_1")})));
    CHECK(h != digest_levels(level_set({loaded("/Game/A/Toilet_1"), loaded("/Game/A/Parking_1")})));
    CHECK(h != digest_levels(level_set({loaded("/Game/A/Toilet_1")})));
    CHECK(h != digest_levels(level_set(
                   {loaded("/Game/A/Toilet_1"), loaded("/Game/A/Parking_1", false), loaded("/Game/A/Parking_2")})));
    // the length keeps "ab" + "c" apart from "a" + "bc"
    CHECK(digest_levels({{"ab", true}, {"c", true}}) != digest_levels({{"a", true}, {"bc", true}}));
    CHECK(digest_levels({}) != h);
}

TEST(diff_levels_lists_each_kind_of_difference)
{
    const std::vector<LevelShown> host{
        {"Decoration_Teepee_01", true}, {"GasStation_lvl2", true}, {"Parking_1", false}, {"Toilet_1", true}};
    const std::vector<LevelShown> local{
        {"GasStation_lvl1_2Addon", true}, {"gasstation_lvl2", true}, {"Parking_1", true}, {"Toilet_1", false}};
    const LevelDiff d = diff_levels(host, local);
    CHECK_EQ(d.host_only.size(), std::size_t{1});
    CHECK((d.host_only.size() == 1 && d.host_only[0] == LevelShown{"Decoration_Teepee_01", true}));
    CHECK(d.local_only == std::vector<std::string>{"GasStation_lvl1_2Addon"});
    CHECK_EQ(d.shown.size(), std::size_t{2});
    CHECK((d.shown.size() == 2 && d.shown[0] == LevelShown{"Parking_1", false} &&
           d.shown[1] == LevelShown{"Toilet_1", true}));
    CHECK(!d.empty());
    CHECK(diff_levels(host, host).empty());
    CHECK(diff_levels({}, {}).empty());
    CHECK_EQ(diff_levels({}, local).local_only.size(), std::size_t{4});
    CHECK_EQ(diff_levels(host, {}).host_only.size(), std::size_t{4});
}

TEST(describe_names_the_levels)
{
    const LevelDiff d = diff_levels({{"Decoration_Teepee_01", true}, {"Parking_1", false}, {"Toilet_1", true}},
                                    {{"GasStation_lvl1_2Addon", true}, {"Parking_1", true}, {"Toilet_1", false}});
    CHECK_EQ(describe(d), std::string("loaded only on the host: Decoration_Teepee_01; loaded only here: "
                                      "GasStation_lvl1_2Addon; shown on the host but hidden here: Toilet_1; "
                                      "hidden on the host but shown here: Parking_1"));
    CHECK_EQ(describe(LevelDiff{}), std::string());
    std::vector<LevelShown> many;
    for (int i = 10; i < 35; ++i)
    {
        many.push_back({"Level_" + std::to_string(i), true});
    }
    const std::string text = describe(diff_levels(many, {}));
    CHECK(text.find("Level_29") != std::string::npos);
    CHECK(text.find("Level_30") == std::string::npos);
    CHECK(text.ends_with(" and 5 more"));
}

TEST(level_fixes_turn_the_local_set_into_the_hosts)
{
    const std::vector<LevelShown> host{{"Decoration_Teepee_01", false}, {"Parking_1", false}, {"Toilet_1", true}};
    const std::vector<LevelShown> local{{"GasStation_lvl1_2Addon", true}, {"Parking_1", true}, {"Toilet_1", true}};
    const auto fixes = level_fixes(diff_levels(host, local));
    CHECK_EQ(fixes.size(), std::size_t{3});
    if (fixes.size() == 3)
    {
        CHECK(fixes[0].level == "GasStation_lvl1_2Addon" && !fixes[0].loaded && !fixes[0].visible);
        CHECK(fixes[1].level == "Decoration_Teepee_01" && fixes[1].loaded && !fixes[1].visible);
        CHECK(fixes[2].level == "Parking_1" && fixes[2].loaded && !fixes[2].visible);
    }
    for (const auto& f : fixes)
    {
        CHECK(f.valid());
    }
    // applied, the client's set matches the host's
    std::vector<LevelReading> after{loaded("/Game/X/Toilet_1")};
    for (const auto& f : fixes)
    {
        after.push_back(LevelReading{"/Game/X/" + f.level, StreamState{f.loaded, f.visible}});
    }
    CHECK_EQ(digest_levels(level_set(after)), digest_levels(host));
}

TEST(level_set_message_round_trips_and_checks_its_size)
{
    const LevelSetMsg msg{{{"GasStation_lvl2", true}, {"Roof_GableWood_Level_2", false}}};
    const auto decoded = decode(encode(msg));
    const auto* m = decoded ? std::get_if<LevelSetMsg>(&*decoded) : nullptr;
    CHECK(m != nullptr);
    CHECK(m && m->levels == msg.levels);
    CHECK(direction_of<LevelSetMsg>() == Direction::ToClient);
    CHECK((LevelSetMsg{}).valid());
    CHECK(!(LevelSetMsg{{LevelShown{"", true}}}.valid()));
    LevelSetMsg full;
    full.levels.assign(k_max_level_set + 1, LevelShown{"Parking_1", true});
    CHECK(!full.valid());
}
