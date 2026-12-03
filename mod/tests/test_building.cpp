#include "Check.h"

#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/sync/BuildingSync.h"

#include <cstdint>
#include <string>
#include <vector>

using namespace gsscoop::core;

TEST(building_args_round_trip)
{
    CHECK_EQ(decode_name_arg(encode_name_arg("Camera_Picnic_Sector_0")).value_or(""),
             std::string("Camera_Picnic_Sector_0"));
    CHECK_EQ(decode_level_arg(encode_level_arg(3)).value_or(0), 3);
}

TEST(building_args_reject_bad_input)
{
    CHECK(!decode_name_arg(encode_name_arg("")).has_value());
    Bytes extra = encode_name_arg("Garage_lvl1");
    extra.push_back(0);
    CHECK(!decode_name_arg(extra).has_value());
    CHECK(!decode_level_arg(encode_level_arg(0)).has_value());
    CHECK(!decode_level_arg(encode_level_arg(-2)).has_value());
    CHECK(!decode_level_arg(encode_level_arg(k_max_building_level + 1)).has_value());
    Bytes short_level = encode_level_arg(2);
    short_level.pop_back();
    CHECK(!decode_level_arg(short_level).has_value());
}

TEST(building_messages_reject_bad_values)
{
    const auto level = [](NetId id, std::int32_t n) { return BuildingLevelMsg{id, n, true}.valid(); };
    const auto state = [](const char* name, bool loaded, bool visible) {
        return LevelStateMsg{name, loaded, visible}.valid();
    };
    CHECK(!level(k_no_entity, 1));
    CHECK(!level(5, -1));
    CHECK(level(5, 0));
    CHECK(!MapUnlockedMsg{}.valid());
    CHECK(!state("Garage_lvl1", false, true));
    CHECK(!state("", true, true));
    CHECK(state("Garage_lvl1", true, false));
}

TEST(building_messages_round_trip)
{
    const auto decoded = decode(encode(Message{BuildingLevelMsg{7, 2, true}}));
    CHECK(decoded.has_value());
    const auto* level = std::get_if<BuildingLevelMsg>(&*decoded);
    CHECK(level != nullptr);
    CHECK_EQ(level->building, NetId{7});
    CHECK_EQ(level->level, 2);
    CHECK(level->upgrade);
    const auto state = decode(encode(Message{LevelStateMsg{"Garage_lvl1", true, false}}));
    CHECK(state.has_value() && std::holds_alternative<LevelStateMsg>(*state));
}

TEST(building_levels_report_first_and_changes)
{
    BuildingLevels levels;
    CHECK(levels.observe(1, 0) == BuildingLevels::Seen::First);
    CHECK(levels.observe(1, 0) == BuildingLevels::Seen::Same);
    CHECK(levels.observe(1, 1) == BuildingLevels::Seen::Changed);
    levels.observe(2, 3);
    const auto snap = levels.snapshot();
    CHECK_EQ(snap.size(), std::size_t{2});
    CHECK_EQ(snap[0].level, 1);
    CHECK(!snap[0].upgrade);
}

TEST(building_level_step_picks_the_path)
{
    const auto step = [](std::int32_t local, std::int32_t level, bool upgrade) {
        return level_step(local, BuildingLevelMsg{5, level, upgrade});
    };
    CHECK(step(1, 1, true) == LevelStep::None);
    CHECK(step(1, 2, true) == LevelStep::Upgrade);
    CHECK(step(1, 2, false) == LevelStep::Load);
    CHECK(step(1, 3, true) == LevelStep::Load);
    CHECK(step(3, 2, true) == LevelStep::Ahead);
}

TEST(building_follower_waits_for_resolve)
{
    BuildingFollower f;
    f.on_host(BuildingLevelMsg{5, 1, false});
    f.on_host(BuildingLevelMsg{5, 2, true});
    f.on_host(BuildingLevelMsg{6, 1, false});
    const auto none = f.take_ready([](NetId) { return false; });
    CHECK(none.empty());
    const auto ready = f.take_ready([](NetId id) { return id == 5; });
    CHECK_EQ(ready.size(), std::size_t{1});
    CHECK_EQ(ready[0].level, 2);  // the newest wins
    CHECK_EQ(f.waiting(), std::size_t{1});
}

TEST(building_follower_reports_local_purchases_once)
{
    BuildingFollower f;
    CHECK(!f.local(5, 1).has_value());  // baseline from the host's save
    f.on_host(BuildingLevelMsg{5, 2, true});
    CHECK(!f.local(5, 2).has_value());  // the host's own upgrade, applied here
    CHECK_EQ(f.local(5, 3).value_or(0), 3);
    CHECK(!f.local(5, 3).has_value());
    f.on_host(BuildingLevelMsg{5, 3, true});
    CHECK(!f.local(5, 3).has_value());
}

TEST(name_set_seeds_silently)
{
    NameSet set;
    const std::vector<std::string> first{"A", "B"};
    const std::vector<std::string> more{"A", "B", "C"};
    CHECK(set.added(first).empty());
    CHECK(set.seeded());
    CHECK_EQ(set.added(more), (std::vector<std::string>{"C"}));
    CHECK(set.added(more).empty());
    CHECK(set.contains("C"));
}

TEST(map_follower_reports_only_unknown_local_maps)
{
    MapFollower f;
    const std::vector<std::string> saved{"A"};
    const std::vector<std::string> with_host{"A", "B"};
    const std::vector<std::string> bought{"A", "B", "C"};
    CHECK(f.local(saved).empty());
    f.on_host("B");
    CHECK(f.local(with_host).empty());
    CHECK_EQ(f.local(bought), (std::vector<std::string>{"C"}));
    CHECK(f.local(bought).empty());
}

TEST(level_tracker_sends_only_inside_the_window)
{
    LevelTracker t;
    t.track(std::vector<std::string>{"Garage_lvl1", "Garage_lvl0"});
    t.track(std::vector<std::string>{"Garage_lvl1"});
    CHECK_EQ(t.tracked().size(), std::size_t{2});
    const StreamState off{false, false};
    const StreamState shown{true, true};
    CHECK(!t.observe("Garage_lvl1", off, 1.0).has_value());    // baseline
    CHECK(!t.observe("Garage_lvl1", shown, 2.0).has_value());  // a preview, no purchase
    t.open_window(3.0);
    const auto msg = t.observe("Garage_lvl1", shown, 4.0);
    CHECK(msg.has_value() && msg->loaded && msg->visible);
    CHECK(!t.observe("Garage_lvl1", shown, 5.0).has_value());
    const auto first = t.observe("Garage_lvl0", off, 6.0);  // first reading inside the window
    CHECK(first.has_value() && !first->loaded);
    CHECK(!t.observe("Garage_lvl1", off, 3.0 + LevelTracker::k_window).has_value());
}

TEST(level_names_compare_short_and_without_case)
{
    CHECK_EQ(short_level_name("/Game/Maps/Sublevels/Garage/Garage_lvl1"), std::string("Garage_lvl1"));
    CHECK_EQ(short_level_name("/Game/Maps/X.X"), std::string("X"));
    CHECK(same_level("/Game/Maps/Garage_LVL1", "garage_lvl1"));
    CHECK(!same_level("MyGarage_lvl1", "Garage_lvl1"));
}
