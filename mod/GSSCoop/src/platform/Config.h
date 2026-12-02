#pragma once
// GSSCoop.ini: one file, every key has a default and a comment, generated on first run.
#include <cstdint>
#include <filesystem>
#include <string>

namespace gsscoop::platform
{

struct Config
{
    std::filesystem::path path;  // where it was read from, for saving changes made in game
    // [Player]
    std::string player_name{"Player"};
    // [Network]
    std::string transport{"Auto"};  // Auto, Steam or ENet
    std::string join_address{"127.0.0.1"};
    std::uint16_t port{7777};
    std::string room_code;  // empty: the host accepts anyone who reaches it
    // [Features]
    bool sync_players{true};
    bool share_money{true};
    bool sync_time{true};
    bool share_shelves{true};
    bool share_warehouse{true};
    bool lock_stations{true};
    bool share_customers{true};
    bool serve_host_customers{true};
    bool no_pause_in_session{true};
    bool show_overlay{true};
    bool name_tags{true};
    bool protect_client_saves{true};
    bool load_host_world{true};
    bool verbose_log{false};
    bool hook_probe{false};
    int suppress_client_logic{1};
};

// Reads path; writes a commented default file first if it does not exist. Never throws.
Config load_or_create_config(const std::filesystem::path& path);

} // namespace gsscoop::platform
