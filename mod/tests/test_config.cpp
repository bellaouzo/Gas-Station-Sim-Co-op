#include "Check.h"
#include "common/Ini.h"
#include "platform/Config.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace gsscoop::platform;

namespace
{

std::filesystem::path fresh_dir(const char* name)
{
    const auto dir = std::filesystem::temp_directory_path() / "gsscoop-tests" / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

TEST(config_switch_spellings)
{
    CHECK(parse_switch("on") == true);
    CHECK(parse_switch(" Yes ") == true);
    CHECK(parse_switch("TRUE") == true);
    CHECK(parse_switch("1") == true);
    CHECK(parse_switch("off") == false);
    CHECK(parse_switch("No") == false);
    CHECK(parse_switch("0") == false);
    CHECK(!parse_switch("maybe").has_value());
    CHECK(!parse_switch("").has_value());
}

TEST(config_new_file_has_the_defaults)
{
    const auto path = fresh_dir("fresh") / "GSSCoop.ini";
    const Config c = load_or_create_config(path);
    CHECK(std::filesystem::exists(path));
    CHECK(!c.migrated);
    CHECK_EQ(c.transport, std::string("Auto"));
    CHECK_EQ(c.join_address, std::string("127.0.0.1"));
    CHECK(c.share_customers && c.serve_host_customers && c.load_host_world && c.show_overlay && c.share_items);
    CHECK_EQ(ini_string(path, L"Sharing", L"ShareItems", ""), std::string("on"));
    CHECK(c.extra_logging == "off" && !c.hook_probe && !c.always_hide_own_customers);
}

TEST(config_reads_readable_switches)
{
    const auto path = fresh_dir("switches") / "GSSCoop.ini";
    load_or_create_config(path);
    ini_write(path, L"Sharing", L"ShareMoney", "off");
    ini_write(path, L"Sharing", L"ShareItems", "off");
    ini_write(path, L"Screen", L"ShowNameTags", "no");
    ini_write(path, L"Screen", L"ShowChat", "off");
    ini_write(path, L"Debug", L"ExtraLogging", "shelves, locks");
    ini_write(path, L"Sharing", L"ShareTime", "nonsense"); // falls back to the default
    const Config c = load_or_create_config(path);
    CHECK(!c.share_money && !c.share_items && !c.name_tags && !c.show_chat && c.sync_time);
    CHECK_EQ(c.extra_logging, std::string("shelves, locks"));
}

TEST(config_old_file_is_moved_to_the_new_layout)
{
    const auto dir = fresh_dir("migrate");
    const auto path = dir / "GSSCoop.ini";
    std::ofstream(path) << "[Player]\nName=Joel\n"
                           "[Network]\nTransport=ENet\nJoinAddress=192.168.1.20\nPort=7778\nRoomCode=K7P2QX\n"
                           "[Features]\nSyncPlayers=1\nShareMoney=0\nLockStations=0\nNameTags=0\nVerboseLog=1\n"
                           "SuppressClientLogic=2\n";
    const Config c = load_or_create_config(path);
    CHECK(c.migrated);
    CHECK(std::filesystem::exists(dir / "GSSCoop.old.ini"));
    CHECK_EQ(c.player_name, std::string("Joel"));
    CHECK_EQ(c.transport, std::string("Direct"));
    CHECK_EQ(c.join_address, std::string("192.168.1.20"));
    CHECK_EQ(c.port, std::uint16_t{7778});
    CHECK_EQ(c.room_code, std::string("K7P2QX"));
    CHECK(c.sync_players && !c.share_money && !c.lock_stations && !c.name_tags);
    CHECK_EQ(c.extra_logging, std::string("on"));
    CHECK(c.always_hide_own_customers);
    CHECK_EQ(ini_string(path, L"Sharing", L"ShareMoney", ""), std::string("off"));
    CHECK_EQ(ini_string(path, L"Features", L"ShareMoney", "gone"), std::string("gone"));

    const Config again = load_or_create_config(path); // already new: left alone
    CHECK(!again.migrated && !again.share_money);
}

TEST(config_reads_colour_and_character)
{
    const auto path = fresh_dir("look") / "GSSCoop.ini";
    const Config fresh = load_or_create_config(path);
    CHECK_EQ(fresh.colour, std::string("Auto"));
    CHECK_EQ(fresh.character, std::string("Auto"));
    CHECK_EQ(ini_string(path, L"Player", L"Colour", ""), std::string("Auto"));
    ini_write(path, L"Player", L"Colour", "Teal");
    ini_write(path, L"Player", L"Character", "Top");
    const Config c = load_or_create_config(path);
    CHECK_EQ(c.colour, std::string("Teal"));
    CHECK_EQ(c.character, std::string("Top"));
}

TEST(config_shown_name_falls_back_to_steam)
{
    CHECK(shown_name("Joel", "SteamJoel") == "Joel");
    CHECK(shown_name("  Joel ", "") == "Joel");
    CHECK(shown_name("Player", "SteamJoel") == "SteamJoel");
    CHECK(shown_name("player", "SteamJoel") == "SteamJoel");
    CHECK(shown_name("", "SteamJoel") == "SteamJoel");
    CHECK(shown_name("  ", " ") == "Player");
    CHECK(shown_name("Player", "") == "Player");
}
