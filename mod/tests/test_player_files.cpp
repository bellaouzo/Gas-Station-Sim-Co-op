#include "Check.h"
#include "platform/PlayerFiles.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace gsscoop::platform;

namespace
{

struct Dir
{
    explicit Dir(const char* name) : path(fs::temp_directory_path() / (std::string("gsscoop-players-") + name))
    {
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~Dir()
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    void save(const std::string& name, int minutes_ago) const
    {
        std::ofstream(path / name, std::ios::binary) << "save";
        fs::last_write_time(path / name, fs::file_time_type::clock::now() - std::chrono::minutes(minutes_ago));
    }
    fs::path path;
};

} // namespace

TEST(player_files_name_the_slot_without_folder_or_extension)
{
    CHECK_EQ(slot_stem("AutoSave17_DM"), std::string("AutoSave17_DM"));
    CHECK_EQ(slot_stem("AutoSave17_DM.sav"), std::string("AutoSave17_DM"));
    CHECK_EQ(slot_stem("C:\\Saves\\GameSave_3_DM.sav"), std::string("GameSave_3_DM"));
    CHECK_EQ(slot_stem(""), std::string());
    CHECK_EQ(player_file("D:/s", "AutoSave17_DM.sav"), fs::path("D:/s") / "GSSCoop" / "players" / "AutoSave17_DM.txt");
}

TEST(player_files_follow_the_newest_world_save)
{
    Dir dir("newest");
    CHECK(!newest_world_slot(dir.path).has_value());
    dir.save("AutoSave16_DM.sav", 10);
    dir.save("GameSave_17_DM.sav", 5);
    dir.save("SaveSlots.sav", 0);
    dir.save("GSS_Stats_0.sav", 0);
    CHECK_EQ(newest_world_slot(dir.path).value_or(""), std::string("GameSave_17_DM"));
}

TEST(player_files_round_trip_and_replace)
{
    Dir dir("write");
    std::string error;
    CHECK(!read_player_file(dir.path, "AutoSave1_DM").has_value());
    CHECK(write_player_file(dir.path, "AutoSave1_DM", "one", error));
    CHECK(write_player_file(dir.path, "AutoSave1_DM.sav", "two", error));
    CHECK_EQ(read_player_file(dir.path, "AutoSave1_DM").value_or(""), std::string("two"));
    CHECK(!write_player_file(dir.path, "", "x", error) && !error.empty());
    CHECK(!read_player_file(dir.path, "").has_value());
}

TEST(player_files_of_deleted_saves_are_pruned)
{
    Dir dir("prune");
    std::string error;
    dir.save("AutoSave18_DM.sav", 0);
    CHECK(write_player_file(dir.path, "AutoSave13_DM", "old", error));
    CHECK(write_player_file(dir.path, "AutoSave18_DM", "new", error));
    CHECK_EQ(prune_player_files(dir.path), 1);
    CHECK(!read_player_file(dir.path, "AutoSave13_DM").has_value());
    CHECK(read_player_file(dir.path, "AutoSave18_DM").has_value());
    CHECK_EQ(prune_player_files(dir.path / "missing"), 0);
}
