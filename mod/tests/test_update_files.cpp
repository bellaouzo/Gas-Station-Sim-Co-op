#include "Check.h"
#include "platform/update/Sha256.h"
#include "platform/update/UpdateFiles.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <Windows.h>

namespace fs = std::filesystem;
using namespace gsscoop::platform;

namespace
{

struct Dirs
{
    fs::path root, mod, updates;

    explicit Dirs(const char* name)
    {
        root = fs::temp_directory_path() / (std::string("gsscoop-update-") + name);
        fs::remove_all(root);
        mod = root / "Mods" / "GSSCoop";
        updates = root / "Saved" / "GSSCoop" / "updates";
        fs::create_directories(mod / "dlls");
        fs::create_directories(mod / "config");
    }
    ~Dirs()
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

NewFile file(const std::string& path, const std::string& text)
{
    return {path, std::vector<std::uint8_t>(text.begin(), text.end())};
}

// Opens the file the way the Windows loader holds a DLL: others may read and rename it, not write it.
HANDLE hold_like_a_dll(const fs::path& path)
{
    return CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL, nullptr);
}

// No sharing of deletes, so the file can't be renamed.
HANDLE hold_tight(const fs::path& path)
{
    return CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                       nullptr);
}

} // namespace

TEST(sha256_known_values)
{
    const std::string abc = "abc";
    CHECK_EQ(sha256_hex(std::vector<std::uint8_t>(abc.begin(), abc.end())),
             std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    CHECK_EQ(sha256_hex({}), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    Dirs d("sha");
    write(d.root / "abc.txt", "abc");
    CHECK_EQ(sha256_file(d.root / "abc.txt"),
             std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    CHECK(sha256_file(d.root / "missing.txt").empty());
}

TEST(update_files_swap_in_while_the_dll_is_loaded)
{
    Dirs d("swap");
    write(d.mod / "dlls" / "main.dll", "old dll");
    write(d.mod / "collect-logs.ps1", "old script");
    write(d.mod / "config" / "GSSCoop.ini", "[Player]\nName=Joel\n");
    const fs::path backup = new_backup_dir(d.updates, "0.5.0-beta");
    CHECK_EQ(backup.filename().string(), std::string("backup-0.5.0-beta"));

    HANDLE loaded = hold_like_a_dll(d.mod / "dlls" / "main.dll");
    CHECK(loaded != INVALID_HANDLE_VALUE);
    const auto result = install_files(
        d.mod, {file("dlls/main.dll", "new dll"), file("collect-logs.ps1", "new script"), file("ui/new.png", "png")},
        backup, d.updates / "leftovers.txt");
    CHECK(result.ok);
    CHECK_EQ(read(d.mod / "dlls" / "main.dll"), std::string("new dll"));
    CHECK_EQ(read(d.mod / "collect-logs.ps1"), std::string("new script"));
    CHECK_EQ(read(d.mod / "ui" / "new.png"), std::string("png"));
    CHECK_EQ(read(d.mod / "config" / "GSSCoop.ini"), std::string("[Player]\nName=Joel\n"));
    CHECK_EQ(read(d.mod / "dlls" / "main.dll.old"), std::string("old dll"));
    CHECK_EQ(read(backup / "GSSCoop" / "dlls" / "main.dll"), std::string("old dll"));
    CHECK_EQ(read(backup / "GSSCoop" / "collect-logs.ps1"), std::string("old script"));
    CHECK(!fs::exists(backup / "GSSCoop" / "ui" / "new.png"));
    CHECK(!fs::exists(d.mod / "dlls" / "main.dll.new"));
    CHECK_EQ(read(d.updates / "leftovers.txt"), std::string("dlls/main.dll\ncollect-logs.ps1\n"));
    CloseHandle(loaded);

    // A mapped DLL can't be deleted at all; a handle without delete sharing stands in for that here.
    HANDLE still_loaded = hold_tight(d.mod / "dlls" / "main.dll.old");
    CHECK_EQ(remove_leftovers(d.mod, d.updates / "leftovers.txt"), std::size_t{1});
    CHECK(fs::exists(d.mod / "dlls" / "main.dll.old"));
    CHECK(!fs::exists(d.mod / "collect-logs.ps1.old"));
    CHECK(fs::exists(d.updates / "leftovers.txt"));
    CloseHandle(still_loaded);

    // the next start
    CHECK_EQ(remove_leftovers(d.mod, d.updates / "leftovers.txt"), std::size_t{1});
    CHECK(!fs::exists(d.mod / "dlls" / "main.dll.old"));
    CHECK(!fs::exists(d.updates / "leftovers.txt"));
    CHECK_EQ(read(d.mod / "dlls" / "main.dll"), std::string("new dll"));
    CHECK(new_backup_dir(d.updates, "0.5.0-beta").filename() == "backup-0.5.0-beta-2");
}

TEST(update_files_put_everything_back_on_failure)
{
    Dirs d("undo");
    write(d.mod / "dlls" / "main.dll", "old dll");
    write(d.mod / "ui" / "icon.png", "old icon");
    HANDLE stuck = hold_tight(d.mod / "ui" / "icon.png");
    CHECK(stuck != INVALID_HANDLE_VALUE);
    const auto result = install_files(d.mod, {file("dlls/main.dll", "new dll"), file("ui/icon.png", "new icon")},
                                      new_backup_dir(d.updates, "0.5.0"), d.updates / "leftovers.txt");
    CloseHandle(stuck);
    CHECK(!result.ok);
    CHECK(result.error.find("icon.png") != std::string::npos);
    CHECK_EQ(read(d.mod / "dlls" / "main.dll"), std::string("old dll"));
    CHECK_EQ(read(d.mod / "ui" / "icon.png"), std::string("old icon"));
    CHECK(!fs::exists(d.mod / "dlls" / "main.dll.old"));
    CHECK(!fs::exists(d.mod / "dlls" / "main.dll.new"));
    CHECK(!fs::exists(d.mod / "ui" / "icon.png.new"));
    CHECK(!fs::exists(d.updates / "leftovers.txt"));

    const auto outside = install_files(d.mod, {file("../escape.txt", "x")}, d.updates / "b", d.updates / "l.txt");
    CHECK(!outside.ok);
    CHECK(!fs::exists(d.mod.parent_path() / "escape.txt"));
}

TEST(update_leftovers_recover_a_half_done_swap)
{
    Dirs d("recover");
    // the game closed after main.dll was moved aside and before the new one took its name
    write(d.mod / "dlls" / "main.dll.old", "old dll");
    write(d.mod / "ui" / "icon.png.old", "old icon");
    write(d.mod / "ui" / "icon.png", "new icon");
    write(d.mod / "ui" / "keep.png.old", "not ours");
    write(d.updates / "leftovers.txt", "dlls/main.dll\r\nui/icon.png\n../../evil\n");
    CHECK_EQ(remove_leftovers(d.mod, d.updates / "leftovers.txt"), std::size_t{2});
    CHECK_EQ(read(d.mod / "dlls" / "main.dll"), std::string("old dll"));
    CHECK(!fs::exists(d.mod / "ui" / "icon.png.old"));
    CHECK(fs::exists(d.mod / "ui" / "keep.png.old"));
    CHECK(!fs::exists(d.updates / "leftovers.txt"));
    CHECK_EQ(remove_leftovers(d.mod, d.updates / "leftovers.txt"), std::size_t{0});
}

TEST(update_backups_are_pruned)
{
    Dirs d("prune");
    for (const char* name : {"backup-0.1.0", "backup-0.2.0", "backup-0.3.0", "other"})
    {
        fs::create_directories(d.updates / name);
    }
    auto t = fs::file_time_type::clock::now();
    fs::last_write_time(d.updates / "backup-0.1.0", t - std::chrono::hours(3));
    fs::last_write_time(d.updates / "backup-0.2.0", t - std::chrono::hours(2));
    fs::last_write_time(d.updates / "backup-0.3.0", t - std::chrono::hours(1));
    prune_backups(d.updates, 2);
    CHECK(!fs::exists(d.updates / "backup-0.1.0"));
    CHECK(fs::exists(d.updates / "backup-0.2.0"));
    CHECK(fs::exists(d.updates / "backup-0.3.0"));
    CHECK(fs::exists(d.updates / "other"));
    CHECK(updates_dir({}).empty());
    CHECK(updates_dir("C:/x/Saved/SaveGames") == fs::path("C:/x/Saved/GSSCoop/updates"));
}
