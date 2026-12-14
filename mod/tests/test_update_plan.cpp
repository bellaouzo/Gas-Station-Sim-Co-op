#include "Check.h"
#include "core/update/UpdatePlan.h"

#include <optional>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_hash = "d3d0549d55b6db5c191862d0d8b90b0b9c2ce8200ef4f0b032215d03dbd9de70";

ZipEntry entry(const std::string& name, std::uint32_t size = 10)
{
    ZipEntry e;
    e.name = name;
    e.size = size;
    return e;
}

std::optional<std::string> path_of(const char* name)
{
    return mod_file_path(name);
}

} // namespace

TEST(update_takes_only_the_mods_own_files)
{
    CHECK(path_of("Win64/ue4ss/Mods/GSSCoop/dlls/main.dll") == std::optional<std::string>("dlls/main.dll"));
    CHECK(path_of("Win64/ue4ss/Mods/GSSCoop/ui/icon_host_32.png") == std::optional<std::string>("ui/icon_host_32.png"));
    CHECK(path_of("ue4ss/Mods/GSSCoop/collect-logs.ps1") == std::optional<std::string>("collect-logs.ps1"));
    CHECK(path_of("WIN64/UE4SS/MODS/GSSCOOP/release.txt") == std::optional<std::string>("release.txt"));
    for (const char* refused : {"Win64/ue4ss/Mods/GSSCoop/config/GSSCoop.ini",
                                "Win64/ue4ss/Mods/GSSCoop/GSSCoop.ini",
                                "Win64/ue4ss/Mods/GSSCoop/logs/gsscoop-host.log",
                                "Win64/ue4ss/Mods/GSSCoop/worlds/a/world.sav",
                                "Win64/ue4ss/Mods/GSSCoop/dlls/../../mods.txt",
                                "Win64/ue4ss/Mods/GSSCoop/../mods.txt",
                                "Win64/ue4ss/Mods/GSSCoop/./dlls/main.dll",
                                "Win64/ue4ss/Mods/GSSCoop/dlls//main.dll",
                                "Win64/ue4ss/Mods/GSSCoop/dlls\\main.dll",
                                "Win64/ue4ss/Mods/GSSCoop/C:/x.dll",
                                "Win64/ue4ss/Mods/GSSCoop/.hidden",
                                "Win64/ue4ss/Mods/GSSCoop/ui/",
                                "Win64/ue4ss/Mods/GSSCoop/",
                                "Win64/ue4ss/Mods/mods.txt",
                                "Win64/ue4ss/UE4SS-settings.ini",
                                "Win64/ue4ss/Mods/OtherGSSCoop/x.dll",
                                "Win64/ue4ss/Mods/GSSCoopFast/dlls/main.dll",
                                "Win64/dwmapi.dll",
                                "Win64/steam_appid.txt",
                                "Win64/ue4ss/Mods/GSSCoop/dlls/main.dll ",
                                "Win64/ue4ss/Mods/GSSCoop/dlls/main.dll."})
    {
        CHECK(!mod_file_path(refused).has_value());
    }
    CHECK(is_ue4ss_dll("Win64/ue4ss/UE4SS.dll"));
    CHECK(is_ue4ss_dll("ue4ss/UE4SS.dll"));
    CHECK(!is_ue4ss_dll("Win64/ue4ss/Mods/UE4SS.dll.bak"));
    CHECK(!is_ue4ss_dll("Win64/notue4ss/UE4SS.dll"));
}

TEST(update_plan_from_a_release_zip)
{
    // what package.ps1 puts in the zip
    const std::vector<ZipEntry> entries = {
        entry("Win64/steam_api64.dll"),
        entry("Win64/steam_appid.txt"),
        entry("Win64/dwmapi.dll"),
        entry("Win64/ue4ss/UE4SS.dll"),
        entry("Win64/ue4ss/UE4SS-settings.ini"),
        entry("Win64/ue4ss/Mods/mods.txt"),
        entry("Win64/ue4ss/Mods/shared/UEHelpers/UEHelpers.lua"),
        entry("Win64/ue4ss/Mods/GSSCoop/"),
        entry("Win64/ue4ss/Mods/GSSCoop/dlls/main.dll", 5000),
        entry("Win64/ue4ss/Mods/GSSCoop/ui/icon_host_32.png"),
        entry("Win64/ue4ss/Mods/GSSCoop/collect-logs.ps1"),
        entry("Win64/ue4ss/Mods/GSSCoop/release.txt"),
    };
    const UpdatePlan plan = plan_update(entries);
    CHECK(plan.problem.empty());
    CHECK(plan.ue4ss_dll == std::optional<std::size_t>(3));
    CHECK_EQ(plan.files.size(), std::size_t{4});
    if (plan.files.size() == 4)
    {
        CHECK(plan.files[0].first == 8 && plan.files[0].second == "dlls/main.dll");
        CHECK(plan.files[3].second == "release.txt");
    }

    CHECK(!plan_update({entry("Win64/ue4ss/Mods/GSSCoop/ui/a.png")}).problem.empty()); // no main.dll
    CHECK(!plan_update({entry("Win64/ue4ss/Mods/GSSCoop/dlls/main.dll"), entry("ue4ss/Mods/GSSCoop/dlls/MAIN.dll")})
               .problem.empty());
    CHECK(!plan_update({entry("Win64/ue4ss/Mods/GSSCoop/dlls/main.dll", 0xFFFFFFF0u),
                        entry("Win64/ue4ss/Mods/GSSCoop/dlls/other.dll", 0xFFFFFFF0u)})
               .problem.empty()); // too large
}

TEST(release_marker_tells_release_from_dev_builds)
{
    const auto marker = parse_release_marker("version=0.5.0-beta\r\nmain.dll=sha256:" + k_hash + "\r\n");
    CHECK(marker && marker->version == "0.5.0-beta" && marker->dll_sha256 == k_hash);
    CHECK(is_release_install(marker, "0.5.0-beta", k_hash));
    CHECK(is_release_install(marker, "0.5.0-beta", "D3D0549D55B6DB5C191862D0D8B90B0B9C2CE8200EF4F0B032215D03DBD9DE70"));
    CHECK(!is_release_install(marker, "0.5.0-beta", std::string(64, '0'))); // deploy.ps1 put another build in
    CHECK(!is_release_install(marker, "0.6.0", k_hash));
    CHECK(!is_release_install(marker, "0.5.0-beta", ""));
    CHECK(!is_release_install(std::nullopt, "0.5.0-beta", k_hash));
    CHECK(!parse_release_marker("version=0.5.0\n"));
    CHECK(!parse_release_marker("main.dll=sha256:" + k_hash));
    CHECK(!parse_release_marker("version=0.5.0\nmain.dll=md5:abc\n"));
    CHECK(!parse_release_marker(""));
}
