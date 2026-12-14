#pragma once
// GSSCoop.ini: one file, every key has a default and a comment, generated on first run.
#include "KeyBinds.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::platform
{

struct Config
{
    std::filesystem::path path; // where it was read from, for saving changes made in game
    // [Player]
    std::string player_name{"Player"};
    std::string colour{"Auto"};    // Colour: Auto or a name from core::k_palette, kept as written
    std::string character{"Auto"}; // Character: Auto or a name from core::k_bodies, kept as written
    // [Connection]
    std::string transport{"Auto"};         // Method: Auto, Steam or Direct
    std::string join_address{"127.0.0.1"}; // HostAddress
    std::uint16_t port{7777};
    std::string room_code; // empty: the host accepts anyone who reaches it
    // [Sharing]
    bool sync_players{true};
    bool share_money{true};
    bool share_stats{true}; // station totals and players' stat counters, kept by the host
    bool sync_time{true};
    bool share_shelves{true};
    bool share_warehouse{true};
    bool share_fuel_tank{true};
    bool share_items{true};     // products in hand, dropped and thrown
    bool share_customers{true}; // the host announces its customers; clients show them instead of their own
    bool serve_host_customers{true};
    bool lock_stations{true};
    bool load_host_world{true};
    bool share_building{true}; // upgrades, bought sectors and decorations, their sublevels, wall paint, placed pieces
    bool share_doors{true};    // doors, levers and switches placed in the world
    bool share_vehicles{true}; // player-driven vehicles (Rudy) and the dunes they dig
    bool mirror_host_values{true}; // the field mirror table (game/mirror/MirrorTables.cpp) and mail read state
    bool replay_host_calls{true};  // the call forwarding table
    // [Game]
    bool no_pause_in_session{true};
    bool protect_client_saves{true};
    bool auto_update{true}; // look for a newer release at start; installs only when the player asks
    // [Screen]
    bool show_overlay{true};
    bool name_tags{true};
    bool show_chat{true};
    // [Keys]
    KeyBinds keys{KeyBinds::defaults()};
    std::vector<std::string> key_warnings; // a key name that was not understood, and the default used instead
    // [Debug]
    std::string extra_logging{"off"}; // ExtraLogging: on, off or a list of categories (core/LogCategories.h)
    bool hook_probe{false};
    bool always_hide_own_customers{false};
    bool host_tools{false};        // HostTools, or GSSCOOP_HOST_TOOLS=1
    std::string host_tools_backup; // HostToolsBackup: a SaveGames_backup_* folder name
    int net_lag_ms{};
    int net_loss_percent{};
    int net_duplicate_percent{};

    bool migrated{}; // an old-style file was rewritten in the current layout; the old one is kept beside it
};

// Reads path; writes a commented default file first if it does not exist. Never throws.
Config load_or_create_config(const std::filesystem::path& path);

// Writes one [Keys] entry. False if the file could not be written.
bool save_key(const std::filesystem::path& path, KeyAction action, const KeyChord& chord);

// The name other players see: the configured one, or the Steam name while it is left blank or at the
// default "Player".
std::string shown_name(std::string_view configured, std::string_view steam_name);

} // namespace gsscoop::platform
