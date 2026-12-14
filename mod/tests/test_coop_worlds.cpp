#include "Check.h"
#include "core/session/CoopWorld.h"
#include "platform/SaveGuard.h"
#include "platform/WorldFolders.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace gsscoop::core;
using namespace gsscoop::platform;

namespace
{

struct Dirs
{
    fs::path root, saves;

    explicit Dirs(const char* name)
    {
        root = fs::temp_directory_path() / (std::string("gsscoop-worlds-") + name);
        fs::remove_all(root);
        saves = root / "SaveGames";
        fs::create_directories(saves);
    }
    ~Dirs()
    {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    fs::path save(const std::string& name, const std::string& text, int minutes_ago = 0) const
    {
        std::ofstream(saves / name, std::ios::binary) << text;
        fs::last_write_time(saves / name, fs::file_time_type::clock::now() - std::chrono::minutes(minutes_ago));
        return saves / name;
    }
};

std::string text_of(const fs::path& path)
{
    return read_file(path).value_or("<missing>");
}

} // namespace

TEST(coop_world_meta_round_trips)
{
    WorldMeta meta;
    meta.name = "Station by the lake";
    meta.map = "DemoMapka";
    meta.day = 12;
    meta.money = -50;
    meta.players = {"bellaouzo", "Sam"};
    meta.last_players = {"Sam"};
    meta.created = 100;
    meta.last_played = 200;
    meta.imported_from = "AutoSave37_DM";
    meta.slot = "AutoSave41_DM";
    const WorldMeta back = parse_world_meta(format_world_meta(meta));
    CHECK_EQ(back.name, meta.name);
    CHECK_EQ(back.map, meta.map);
    CHECK(back.day == meta.day && back.money == meta.money);
    CHECK(back.players == meta.players && back.last_players == meta.last_players);
    CHECK_EQ(back.created, 100);
    CHECK_EQ(back.last_played, 200);
    CHECK_EQ(back.imported_from, meta.imported_from);
    CHECK_EQ(back.slot, meta.slot);
}

TEST(coop_world_meta_skips_bad_lines_and_keeps_values_on_one_line)
{
    const WorldMeta meta =
        parse_world_meta("name=A=B\r\nday=x\nmoney=12a\nplayer=\nplayer=Sam\nplayer=Sam\ngarbage\ncreated=-\n");
    CHECK_EQ(meta.name, std::string("A=B"));
    CHECK(!meta.day && !meta.money);
    CHECK_EQ(meta.players.size(), std::size_t{1});
    CHECK_EQ(meta.created, 0);
    WorldMeta broken;
    broken.name = "two\nlines";
    CHECK_EQ(parse_world_meta(format_world_meta(broken)).name, std::string("twolines"));
}

TEST(coop_world_names_are_cleaned_and_numbered)
{
    CHECK_EQ(clean_world_name("  My station \t"), std::string("My station"));
    CHECK_EQ(clean_world_name("a\nb\x01"), std::string("ab"));
    CHECK_EQ(clean_world_name(std::string(60, 'x')).size(), k_max_world_name);
    CHECK_EQ(clean_world_name("   "), std::string());
    CHECK_EQ(clean_world_name("Caf\xc3\xa9"), std::string("Caf\xc3\xa9"));
    CHECK_EQ(clean_world_name("bad\xc3"), std::string("bad"));
    CHECK_EQ(free_world_name({}), std::string("Co-op world 1"));
    CHECK_EQ(free_world_name({"Co-op world 1", "Co-op world 3"}), std::string("Co-op world 2"));
}

TEST(coop_world_ids_are_safe_and_unique)
{
    CHECK(valid_world_id("20261213-195300"));
    CHECK(!valid_world_id("..") && !valid_world_id("a/b") && !valid_world_id("") && !valid_world_id("-x"));
    const std::vector<std::string> taken{"20261213-195300", "20261213-195300-2"};
    const auto is_taken = [&](const std::string& id) {
        return std::find(taken.begin(), taken.end(), id) != taken.end();
    };
    CHECK_EQ(make_world_id("20261213-195300", is_taken), std::string("20261213-195300-3"));
    CHECK_EQ(make_world_id("../x", is_taken), std::string("world"));
}

TEST(coop_world_text_for_the_menu)
{
    CHECK_EQ(money_text(4310), std::string("$4,310"));
    CHECK_EQ(money_text(1234567), std::string("$1,234,567"));
    CHECK_EQ(money_text(-50), std::string("-$50"));
    CHECK_EQ(money_text(0), std::string("$0"));
    CHECK_EQ(names_text({"Sam"}), std::string("Sam"));
    CHECK_EQ(names_text({"bellaouzo", "Sam"}), std::string("bellaouzo and Sam"));
    CHECK_EQ(names_text({"A", "B", "C", "D"}), std::string("A, B, C and D"));
    CHECK_EQ(names_text({"A", "B", "C", "D", "E"}), std::string("A, B, C and 2 more"));
    CHECK_EQ(ago_text(10), std::string("just now"));
    CHECK_EQ(ago_text(60), std::string("1 minute ago"));
    CHECK_EQ(ago_text(7200), std::string("2 hours ago"));
    CHECK_EQ(ago_text(90000), std::string("yesterday"));
    CHECK_EQ(ago_text(3 * 86400), std::string("3 days ago"));
    CHECK_EQ(map_text("DemoMapka"), std::string("base map"));
    CHECK_EQ(level_for_suffix("DM"), std::string("DemoMapka"));
    CHECK_EQ(short_level("/Game/DriveableCar_basic/Maps/DemoMapka.DemoMapka"), std::string("DemoMapka"));
    CHECK_EQ(map_text("/Game/Maps/DemoMapka"), std::string("base map"));
    // 2026-12-13 19:53 as FDateTime ticks: (days from year 1 to 1970 + unix days) * 86400 * 1e7.
    const std::int64_t unix_seconds = 1797191580; // 2026-12-13 19:53:00
    const std::int64_t ticks = (719162LL * 86400 + unix_seconds) * 10'000'000LL;
    CHECK_EQ(date_text(ticks), std::string("13 Dec 19:53"));
    CHECK_EQ(date_text(0), std::string());
}

TEST(coop_world_detail_and_log_line)
{
    WorldMeta meta;
    meta.name = "Lake";
    meta.map = "DemoMapka";
    meta.day = 12;
    meta.money = 4310;
    meta.last_players = {"bellaouzo", "Sam"};
    meta.last_played = 1000;
    CHECK_EQ(world_detail(meta, true, 1000 + 7200),
             std::string("Base map, day 12, $4,310. Played by bellaouzo and Sam 2 hours ago."));
    CHECK_EQ(world_log_text(meta), std::string("'Lake' (day 12, $4,310, last played by bellaouzo and Sam)"));
    WorldMeta fresh;
    fresh.name = "New";
    CHECK_EQ(world_detail(fresh, false, 0), std::string("Not saved yet."));
    CHECK_EQ(world_log_text(fresh), std::string("'New'"));
    WorldMeta a, b;
    a.last_played = 5;
    b.last_played = 9;
    CHECK(played_before(b, a) && !played_before(a, b));
}

TEST(world_folders_create_list_and_delete)
{
    Dirs dirs("folders");
    const fs::path root = worlds_root(dirs.saves);
    CHECK_EQ(root, dirs.root / "GSSCoop" / "worlds");
    CHECK(list_worlds(root).empty());
    std::string error;
    auto world = create_world(root, "20261213-100000", "name=A\n", error);
    CHECK(world.has_value());
    CHECK(!create_world(root, "20261213-100000", "name=B\n", error).has_value());
    CHECK(!create_world(root, "../escape", "name=B\n", error).has_value());
    fs::create_directories(root / "no-meta");
    const auto listed = list_worlds(root);
    CHECK_EQ(listed.size(), std::size_t{1});
    CHECK(!listed.empty() && listed[0].meta_text == "name=A\n" && !listed[0].has_save);
    CHECK(!delete_world(root, "..", error));
    CHECK(!delete_world(root, "missing", error));
    CHECK(delete_world(root, "20261213-100000", error));
    CHECK(!fs::exists(root / "20261213-100000"));
    CHECK(fs::exists(dirs.saves));
}

TEST(world_folders_import_copies_the_save_and_its_records)
{
    Dirs dirs("import");
    dirs.save("AutoSave37_DM.sav", "world-37", 30);
    dirs.save("GameSave_38_DM.sav", "world-38", 10);
    dirs.save("SaveSlots.sav", "slots");
    fs::create_directories(dirs.saves / "GSSCoop" / "players");
    std::ofstream(dirs.saves / "GSSCoop" / "players" / "AutoSave37_DM.txt", std::ios::binary) << "[player 5]\n";
    std::vector<SlotRow> rows{{"AutoSave37_DM", 1, 300, 9, "DemoMapka"},
                              {"GameSave_38_DM", 2, 200, 10, "DemoMapka"},
                              {"AutoSave1_DM", 3, 900, 1, "DemoMapka"}};
    const auto choices = importable_saves(dirs.saves, rows);
    CHECK_EQ(choices.size(), std::size_t{2}); // AutoSave1 has no file
    CHECK(choices.size() == 2 && choices[0].slot == "AutoSave37_DM" && choices[0].has_records && choices[0].days == 9 &&
          !choices[1].has_records);
    const auto from_files = importable_saves(dirs.saves, {});
    CHECK(from_files.size() == 2 && from_files[0].slot == "GameSave_38_DM");

    std::string error;
    const auto world = create_world(worlds_root(dirs.saves), "w1", "name=A\n", error);
    CHECK(world && import_into(*world, dirs.saves, "AutoSave37_DM", error));
    CHECK_EQ(text_of(world->save()), std::string("world-37"));
    CHECK_EQ(text_of(world->records()), std::string("[player 5]\n"));
    CHECK_EQ(fs::last_write_time(world->save()), fs::last_write_time(dirs.saves / "AutoSave37_DM.sav"));
    CHECK_EQ(text_of(dirs.saves / "AutoSave37_DM.sav"), std::string("world-37"));
    CHECK(!import_into(*world, dirs.saves, "Missing_DM", error) && !error.empty());
}

TEST(world_folders_pick_a_free_slot_and_remember_the_active_world)
{
    Dirs dirs("slots");
    dirs.save("AutoSave9001_DM.sav", "x");
    CHECK_EQ(free_slot_name(dirs.saves, "DM"), std::string("AutoSave9002_DM"));
    CHECK_EQ(free_slot_name(dirs.saves, ""), std::string("AutoSave9002_DM"));
    CHECK(is_world_save(free_slot_name(dirs.saves, "DM") + ".sav"));
    const fs::path root = worlds_root(dirs.saves);
    CHECK(!active_world(root).has_value());
    mark_active(root, "w1");
    CHECK_EQ(active_world(root).value_or(""), std::string("w1"));
    clear_active(root);
    CHECK(!active_world(root).has_value());
    CHECK_EQ(time_stamp().size(), std::size_t{15});
    CHECK(unix_now() > 1700000000);
}

TEST(save_guard_tells_saves_written_since_it_was_armed)
{
    Dirs dirs("changed");
    const fs::path own = dirs.save("AutoSave5_DM.sav", "mine", 60);
    SaveGuard guard(dirs.saves, dirs.root / "GSSCoop");
    CHECK(!guard.changed_since_arm(own));
    CHECK(guard.arm().ok);
    CHECK(!guard.changed_since_arm(own));
    const fs::path coop = dirs.save("AutoSave9001_DM.sav", "co-op");
    CHECK(guard.changed_since_arm(coop));
    dirs.save("AutoSave5_DM.sav", "overwritten");
    CHECK(guard.changed_since_arm(own));
    CHECK(!guard.changed_since_arm(dirs.saves / "Missing.sav"));
    const auto result = guard.restore();
    CHECK(result.ok && result.set_aside == 2);
    CHECK_EQ(text_of(own), std::string("mine"));
    CHECK(!fs::exists(coop));
}
