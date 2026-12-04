#include "Check.h"
#include "platform/SaveBackups.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;
using namespace gsscoop::platform;

namespace
{

struct Saved
{
    fs::path root, saves;

    explicit Saved(const char* name)
    {
        root = fs::temp_directory_path() / (std::string("gsscoop-backups-") + name);
        fs::remove_all(root);
        saves = root / "SaveGames";
        fs::create_directories(saves);
    }
    ~Saved()
    {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

void write(const fs::path& path, const std::string& text)
{
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::string read(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace

TEST(save_backup_names_parse)
{
    const auto dated = parse_backup_name("SaveGames_backup_20261202-before-garage");
    CHECK(dated.has_value());
    CHECK_EQ(dated->date, std::string("20261202"));
    CHECK_EQ(dated->label, std::string("before-garage"));
    const auto bare = parse_backup_name("SaveGames_backup_old");
    CHECK(bare.has_value());
    CHECK_EQ(bare->date, std::string(""));
    CHECK_EQ(bare->label, std::string("old"));
    CHECK_EQ(parse_backup_name("SaveGames_backup_20261201")->label, std::string("20261201"));
    CHECK(!parse_backup_name("SaveGames"));
    CHECK(!parse_backup_name("SaveGames_backup_"));
    CHECK_EQ(today_text().size(), std::size_t{8});
}

TEST(save_backups_are_listed_and_named_uniquely)
{
    Saved s("list");
    fs::create_directories(s.root / "SaveGames_backup_20261203-before-revert");
    fs::create_directories(s.root / "SaveGames_backup_20261201-tutorial");
    fs::create_directories(s.root / "GSSCoop");
    write(s.root / "SaveGames_backup_20261209-file", "not a folder");
    const auto list = list_backups(s.saves);
    CHECK_EQ(list.size(), std::size_t{2});
    CHECK_EQ(list[0].label, std::string("tutorial"));
    CHECK_EQ(free_backup_name(s.saves, "20261203", "before-revert"),
             std::string("SaveGames_backup_20261203-before-revert-2"));
    CHECK_EQ(free_backup_name(s.saves, "20261204", "x"), std::string("SaveGames_backup_20261204-x"));
}

TEST(save_backup_copies_and_restore_keeps_the_backup)
{
    Saved s("restore");
    write(s.saves / "AutoSave1_DM.sav", "current");
    write(s.saves / "sub" / "slot.sav", "current slot");
    const auto copy = back_up_saves(s.saves, "20261204", "before-restore");
    CHECK(copy.error.empty());
    CHECK_EQ(copy.path.filename().string(), std::string("SaveGames_backup_20261204-before-restore"));
    CHECK_EQ(read(copy.path / "sub" / "slot.sav"), std::string("current slot"));

    const fs::path test_save = s.root / "SaveGames_backup_20261202-before-garage";
    write(test_save / "AutoSave3_DM.sav", "garage");
    CHECK(replace_saves(s.saves, test_save).empty());
    CHECK_EQ(read(s.saves / "AutoSave3_DM.sav"), std::string("garage"));
    CHECK(!fs::exists(s.saves / "AutoSave1_DM.sav"));
    CHECK_EQ(read(test_save / "AutoSave3_DM.sav"), std::string("garage"));
    CHECK(!fs::exists(s.root / "SaveGames_restoring"));
    CHECK(!fs::exists(s.root / "SaveGames_replaced"));
    CHECK_EQ(list_backups(s.saves).size(), std::size_t{2});
}

TEST(save_restore_from_a_missing_backup_changes_nothing)
{
    Saved s("missing");
    write(s.saves / "AutoSave1_DM.sav", "current");
    CHECK(!replace_saves(s.saves, s.root / "SaveGames_backup_nope").empty());
    CHECK_EQ(read(s.saves / "AutoSave1_DM.sav"), std::string("current"));
}
