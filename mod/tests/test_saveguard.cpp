#include "Check.h"
#include "platform/SaveGuard.h"
#include "platform/WorldSave.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using gsscoop::platform::is_world_save;
using gsscoop::platform::saved_dir_name;
using gsscoop::platform::SaveGuard;
using gsscoop::platform::set_aside_to_remove;

namespace
{

struct Dirs
{
    fs::path root, saves, backup;

    explicit Dirs(const char* name)
    {
        root = fs::temp_directory_path() / (std::string("gsscoop-saveguard-") + name);
        fs::remove_all(root);
        saves = root / "SaveGames";
        backup = root / "GSSCoop";
        fs::create_directories(saves);
    }
    ~Dirs()
    {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

void write(const fs::path& path, const std::string& text)
{
    std::ofstream(path, std::ios::binary) << text;
}

std::string read(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::size_t count_files(const fs::path& dir)
{
    if (!fs::exists(dir))
    {
        return 0;
    }
    std::size_t n = 0;
    for (const auto& e : fs::recursive_directory_iterator(dir))
    {
        n += e.is_regular_file() ? 1 : 0;
    }
    return n;
}

} // namespace

TEST(saveguard_world_saves_are_slots_autosaves_and_manual_saves)
{
    CHECK(is_world_save("AutoSave7_DM.sav"));
    CHECK(is_world_save("GameSave_27_DM.sav"));
    CHECK(is_world_save("SaveSlots.sav"));
    CHECK(!is_world_save("GSS_Stats_0.sav"));
    CHECK(!is_world_save("AchievementProfile0.sav"));
    CHECK(!is_world_save("AutoSave7_DM.sav.bak"));
}

TEST(saveguard_saved_dir_follows_the_engine_suffix)
{
    CHECK(saved_dir_name(L"\"D:/Games/GSS2-Win64-Shipping.exe\" -windowed -log") == L"Saved");
    CHECK(saved_dir_name(L"game.exe -windowed -saveddirsuffix=Client -log") == L"Saved_Client");
    CHECK(saved_dir_name(L"game.exe -SavedDirSuffix=\"Two Words\" -log") == L"Saved_TwoWords");
    CHECK(saved_dir_name(L"game.exe -saveddirsuffix=a.b-c_2,x") == L"Saved_abc_2");
    CHECK(saved_dir_name(L"game.exe -saveddirsuffix=!! -log") == L"Saved");
    CHECK(saved_dir_name(L"game.exe -saveddirsuffix=") == L"Saved");
    CHECK(saved_dir_name(L"game.exe -enginesaveddirsuffix=Client") == L"Saved");
}

TEST(saveguard_untouched_saves_round_trip)
{
    Dirs d("roundtrip");
    write(d.saves / "AutoSave6_DM.sav", "auto6");
    write(d.saves / "SaveSlots.sav", "slots");
    SaveGuard guard(d.saves, d.backup);
    CHECK(!guard.armed());

    const auto armed = guard.arm();
    CHECK(armed.ok);
    CHECK_EQ(armed.files, 2);
    CHECK(guard.armed());

    const auto restored = guard.restore();
    CHECK(restored.ok);
    CHECK_EQ(restored.files, 0);
    CHECK_EQ(restored.set_aside, 0);
    CHECK(!guard.armed());
    CHECK_EQ(read(d.saves / "AutoSave6_DM.sav"), std::string("auto6"));
}

TEST(saveguard_session_saves_are_set_aside_and_originals_put_back)
{
    Dirs d("session");
    write(d.saves / "AutoSave6_DM.sav", "mine");
    write(d.saves / "GameSave_5_DM.sav", "manual");
    write(d.saves / "SaveSlots.sav", "slots");
    write(d.saves / "GSS_Stats_0.sav", "stats");
    SaveGuard guard(d.saves, d.backup);
    CHECK(guard.arm().ok);

    write(d.saves / "AutoSave6_DM.sav", "co-op state"); // overwritten during the session
    write(d.saves / "AutoSave7_DM.sav", "co-op new");   // new autosave slot
    write(d.saves / "SaveSlots.sav", "slots+1");
    fs::remove(d.saves / "GameSave_5_DM.sav");
    write(d.saves / "GSS_Stats_0.sav", "stats+1"); // not a world save, left alone

    const auto r = guard.restore();
    CHECK(r.ok);
    CHECK_EQ(r.set_aside, 3);
    CHECK_EQ(r.files, 3);
    CHECK_EQ(read(d.saves / "AutoSave6_DM.sav"), std::string("mine"));
    CHECK_EQ(read(d.saves / "GameSave_5_DM.sav"), std::string("manual"));
    CHECK_EQ(read(d.saves / "SaveSlots.sav"), std::string("slots"));
    CHECK(!fs::exists(d.saves / "AutoSave7_DM.sav"));
    CHECK_EQ(read(d.saves / "GSS_Stats_0.sav"), std::string("stats+1"));
    CHECK_EQ(count_files(guard.set_aside_root()), std::size_t{3});
}

TEST(saveguard_covers_the_slot_a_joiner_loads_the_host_world_from)
{
    const std::string host = "host world";
    const auto data = std::span(reinterpret_cast<const std::uint8_t*>(host.data()), host.size());
    for (const bool own_saves : {true, false})
    {
        Dirs d(own_saves ? "join-slot" : "join-slot-none");
        if (own_saves)
        {
            write(d.saves / "AutoSave2_DM.sav", "mine");
            write(d.saves / "SaveSlots.sav", "slots");
        }
        SaveGuard guard(d.saves, d.backup);
        CHECK(guard.arm().ok);
        const auto written = gsscoop::platform::write_host_save(d.saves, data, "AutoSave9_DM.sav");
        CHECK(written.error.empty() && is_world_save(written.slot + ".sav"));

        const auto r = guard.restore();
        CHECK(r.ok);
        CHECK(!fs::exists(d.saves / "AutoSave9_DM.sav"));
        CHECK_EQ(r.set_aside, own_saves ? 2 : 1);
        if (own_saves)
        {
            CHECK_EQ(read(d.saves / "AutoSave2_DM.sav"), std::string("mine"));
            CHECK_EQ(read(d.saves / "SaveSlots.sav"), std::string("slots"));
        }
    }
}

TEST(saveguard_rearming_keeps_the_first_backup)
{
    Dirs d("rearm");
    write(d.saves / "AutoSave6_DM.sav", "mine");
    SaveGuard guard(d.saves, d.backup);
    CHECK(guard.arm().ok);
    write(d.saves / "AutoSave6_DM.sav", "co-op state");
    CHECK_EQ(guard.arm().files, 0); // rejoin in the same world
    CHECK(guard.restore().ok);
    CHECK_EQ(read(d.saves / "AutoSave6_DM.sav"), std::string("mine"));
}

TEST(saveguard_own_or_dead_owner_backup_is_not_held_elsewhere)
{
    Dirs d("owner");
    write(d.saves / "AutoSave6_DM.sav", "mine");
    SaveGuard guard(d.saves, d.backup);
    CHECK(!guard.held_by_other_instance());
    CHECK(guard.arm().ok);
    CHECK(!guard.held_by_other_instance());        // armed by this process
    write(d.backup / "armed", "pid=4294967290\n"); // no such process
    CHECK(!guard.held_by_other_instance());
    write(d.backup / "armed", "no pid line\n");
    CHECK(!guard.held_by_other_instance());
}

TEST(saveguard_survives_a_restart_and_restore_without_backup_is_a_no_op)
{
    Dirs d("restart");
    write(d.saves / "AutoSave6_DM.sav", "mine");
    {
        SaveGuard before_crash(d.saves, d.backup);
        CHECK(before_crash.arm().ok);
    }
    write(d.saves / "AutoSave6_DM.sav", "co-op state");
    SaveGuard after_restart(d.saves, d.backup);
    CHECK(after_restart.armed());
    CHECK(after_restart.restore().ok);
    CHECK_EQ(read(d.saves / "AutoSave6_DM.sav"), std::string("mine"));

    const auto again = after_restart.restore();
    CHECK(again.ok);
    CHECK_EQ(again.files, 0);
}

TEST(saveguard_leaving_then_loading_the_menu_keeps_own_saves)
{
    Dirs d("leave");
    write(d.saves / "AutoSave6_DM.sav", "mine");
    write(d.saves / "SaveSlots.sav", "slots");
    SaveGuard guard(d.saves, d.backup);
    CHECK(guard.arm().ok);
    write(d.saves / "AutoSave6_DM.sav", "host world"); // written over for Continue

    CHECK(guard.restore().ok); // on leaving
    CHECK(guard.arm().ok);
    write(d.saves / "AutoSave7_DM.sav", "host world, autosaved after leaving");
    write(d.saves / "SaveSlots.sav", "slots+1");

    const auto r = guard.restore(); // the main menu loads
    CHECK(r.ok);
    CHECK_EQ(r.set_aside, 2);
    CHECK(!guard.armed());
    CHECK_EQ(read(d.saves / "AutoSave6_DM.sav"), std::string("mine"));
    CHECK_EQ(read(d.saves / "SaveSlots.sav"), std::string("slots"));
    CHECK(!fs::exists(d.saves / "AutoSave7_DM.sav"));
}

TEST(saveguard_set_aside_keeps_the_newest_folders)
{
    using Names = std::vector<std::string>;
    const Names names = {"20261213-195301-2", "20261212-080000",    "notes",
                         "20261213-195301",   "20261213-195301-10", "2026121-195301",
                         "20261214-000000-1", "20261214-000000"};
    CHECK(set_aside_to_remove(names, 2) == Names({"20261212-080000", "20261213-195301", "20261213-195301-2"}));
    CHECK(set_aside_to_remove(names, 5).empty());
    CHECK(set_aside_to_remove(names, 0).size() == 5);
    CHECK(set_aside_to_remove({}, 0).empty());
}

TEST(saveguard_prune_set_aside_removes_old_folders_only)
{
    Dirs d("prune");
    SaveGuard guard(d.saves, d.backup);
    CHECK_EQ(guard.prune_set_aside(1), std::size_t{0}); // no folder yet
    const fs::path root = guard.set_aside_root();
    for (const char* name : {"20261201-100000", "20261202-100000", "20261203-100000", "mine"})
    {
        fs::create_directories(root / name);
        write(root / name / "AutoSave3_DM.sav", "x");
    }
    write(root / "20261130-100000", "a file, not a folder");
    CHECK_EQ(guard.prune_set_aside(2), std::size_t{1});
    CHECK(!fs::exists(root / "20261201-100000"));
    CHECK(fs::exists(root / "20261202-100000" / "AutoSave3_DM.sav"));
    CHECK(fs::exists(root / "20261203-100000"));
    CHECK(fs::exists(root / "mine"));
    CHECK(fs::exists(root / "20261130-100000"));
}
