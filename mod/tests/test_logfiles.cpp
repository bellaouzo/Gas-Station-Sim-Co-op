#include "Check.h"

#include "platform/LogFiles.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using gsscoop::platform::clean_role;
using gsscoop::platform::log_file_name;
using gsscoop::platform::prune_logs;

namespace
{

std::tm at(int year, int month, int day, int hour, int min, int sec)
{
    std::tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min = min;
    t.tm_sec = sec;
    return t;
}

void touch(const fs::path& path, int age_minutes)
{
    std::ofstream(path) << "x";
    fs::last_write_time(path, fs::file_time_type::clock::now() - std::chrono::minutes(age_minutes));
}

} // namespace

TEST(logfiles_name_has_role_and_start_time)
{
    CHECK_EQ(log_file_name("host", 42, at(2026, 12, 3, 14, 5, 2)), std::string("gsscoop-host-20261203-140502.log"));
    CHECK_EQ(log_file_name("", 1234, at(2026, 1, 9, 0, 0, 0)), std::string("gsscoop-pid1234-20260109-000000.log"));
}

TEST(logfiles_role_keeps_letters_and_digits_only)
{
    CHECK_EQ(clean_role("client 2"), std::string("client2"));
    CHECK_EQ(clean_role("..\\x/y"), std::string("xy"));
    CHECK_EQ(log_file_name("../", 7, at(2026, 1, 1, 1, 1, 1)), std::string("gsscoop-pid7-20260101-010101.log"));
}

TEST(logfiles_prune_keeps_the_newest_and_other_files)
{
    const fs::path dir = fs::temp_directory_path() / "gsscoop-logfiles-prune";
    fs::remove_all(dir);
    fs::create_directories(dir);
    touch(dir / "gsscoop-host-1.log", 30);
    touch(dir / "gsscoop-client-1.log", 20);
    touch(dir / "gsscoop-host-2.log", 10);
    touch(dir / "gsscoop-client-2.log", 1);
    touch(dir / "notes.txt", 60);

    prune_logs(dir, 2);
    CHECK(!fs::exists(dir / "gsscoop-host-1.log"));
    CHECK(!fs::exists(dir / "gsscoop-client-1.log"));
    CHECK(fs::exists(dir / "gsscoop-host-2.log"));
    CHECK(fs::exists(dir / "gsscoop-client-2.log"));
    CHECK(fs::exists(dir / "notes.txt"));

    prune_logs(dir / "missing", 2);  // no folder yet: nothing to do, no throw
    fs::remove_all(dir);
}
