#include "Config.h"

#include "common/Ini.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <system_error>
#include <utility>
#include <vector>

namespace gsscoop::platform
{
namespace
{

constexpr const char* k_default_top = R"(; GSSCoop settings. Delete this file to get the defaults back.
; Settings that switch something take on or off.

[Player]
; Your name, shown to the other players. Leave it as Player to use your Steam name.
Name=Player
; Your colour, on your name tag, in the player list and on your character's top for the other players:
; Auto, Orange, Blue, Pink, Lime, Purple, Teal, Yellow or Red. Auto gets one nobody else has.
Colour=Auto
; The character the other players see you as: Auto, Hoodie, Tshirt, Party or Top. Auto picks one for you.
Character=Auto

[Connection]
; How to connect: Auto (Steam and direct), Steam (Steam only), or Direct (IP address only, no Steam).
Method=Auto
; The host to join without Steam (the Join key in game, F8 by default): an IP address, 127.0.0.1 for
; two copies of the game on one PC, or steam: followed by the host's 64-bit Steam ID.
HostAddress=127.0.0.1
; The UDP port to host on and connect to. To host over the internet without Steam, allow it in your
; firewall and forward it on your router.
Port=7777
; Hosting: only players who enter this code can join. Leave it empty to let anyone in.
; Joining: the host's code. Capital letters don't matter. Steam invites and room codes fill it in for you.
RoomCode=

[Sharing]
; See the other players walking around your station.
ShowOtherPlayers=on
; One wallet for everyone, kept by the host.
ShareMoney=on
; Station totals (register, fuel and garage earnings, money earned and spent, the throw record) are the
; host's, and what you do counts in them.
ShareStats=on
; Everyone follows the host's clock and day.
ShareTime=on
; Everyone stocks and sells from the same shelves.
ShareShelves=on
; Everyone uses the same warehouse.
ShareWarehouse=on
; Everyone fuels from the same station tank, and a tanker fills it for everyone.
ShareFuelTank=on
; Products other players carry, drop and throw show up for you, and only one player can hold each.
ShareItems=on
; Everyone sees the host's customers. With off, each player gets their own.
ShareCustomers=on
; Other players can check out and fuel the host's customers.
ServeSharedCustomers=on
; Only one player at a time can use each register and fuel pump.
OnePlayerPerStation=on
; Joining loads the host's station first, so you see their building and progress.
; You need a save of your own on the same map to join this way.
LoadHostStation=on
; Building upgrades, bought sectors, decorations, campers and wall paint happen in the host's game and show for everyone,
; and so do shelves and decorations placed, moved or stored with the hammer.
ShareBuilding=on
; Doors, levers and switches (the warehouse doors, the open sign, the car wash) follow the host's game.
ShareDoors=on
; Rudy the digger: one driver at a time, and everyone sees it drive, dig and empty its bucket, and the dunes it digs.
ShareVehicles=on
; Copy the host's values that have no setting of their own. Only switched-on entries are copied.
; Mail read on the PC is read for everyone.
CopyHostValues=on
; Repeat the host's game events that have no setting of their own. Only switched-on entries are repeated.
RepeatHostEvents=on

[Game]
; The pause menu (Esc) doesn't stop the game while you play together.
KeepPlayingWhenPaused=on
; Your own saves are backed up when you join someone and put back when you leave.
ProtectMySaves=on
; Look on GitHub for a newer GSSCoop when the game starts and offer it on the main menu. Nothing is
; downloaded until you press Update there.
AutoUpdate=on

[Screen]
; The co-op status bar, messages and player list (hold the PlayerList key, Left Alt by default).
ShowHud=on
; Names above the other players.
ShowNameTags=on
; Text chat with the other players (the Chat key, Y by default). With off you neither see nor send lines.
ShowChat=on

)";

// Also added to files made before it existed.
constexpr const char* k_keys_section = R"([Keys]
; The co-op keys. The main menu's Co-op keys screen and the Co-op tab (Ctrl+O) change them too.
; A key is a name such as F6, K, Insert, Numpad5, LeftAlt or Mouse4, with Ctrl+, Shift+ or Alt+ in
; front for a combination. None turns a key off. A name that isn't understood gets the default.
; Start hosting your game. Press again to end the session.
Host=F6
; Join HostAddress without Steam. Press again to end the session.
Join=F8
; Hold to show the player list with ping.
PlayerList=LeftAlt
; Write the session's state to the log, for bug reports.
WriteState=Shift+F6
; Put a marker on what you look at for every player to see. Look at nothing nearby to take it away.
Mark=MiddleMouse
; Type to the other players. Enter sends, Esc cancels.
Chat=Y

)";

constexpr const char* k_default_bottom = R"([Debug]
; More detail in the log: on, off, or only some parts, such as shelves,locks. The parts are net, entities,
; shelves, warehouse, locks, customers, checkout, fuel, items, building, money, mirror, delivery,
; maintenance, quests and general (everything else).
ExtraLogging=off
; Log every money change and customer payout.
LogMoney=off
; Never spawn this game's own customers, even when not playing together (to test with one game).
AlwaysHideOwnCustomers=off
; The Host tools tab in the UE4SS window: money, items, upgrades and more for testing. Also on when the
; GSSCOOP_HOST_TOOLS environment variable is 1.
HostTools=off
; The SaveGames_backup_ folder beside SaveGames that the Host tools' restore button puts back. Leave it
; empty to pick from every backup.
HostToolsBackup=
; Hold back everything this game sends by about this many milliseconds, to try a slow connection. Position
; updates vary by half that either way, so some arrive out of order.
NetLagMs=0
; Throw away this share of the position updates and other unreliable packets this game sends.
NetLossPercent=0
; Send this share of the unreliable packets twice.
NetDuplicatePercent=0
)";

std::string default_ini()
{
    return std::string(k_default_top) + k_keys_section + k_default_bottom;
}

constexpr const char* k_missing = "\x01";

std::string read(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key)
{
    return ini_string(path, section, key, k_missing);
}

// Files from 0.1.0-alpha and earlier used [Network] and [Features] with other key names.
enum class Kind
{
    Text,
    Switch,
    Method,
};

struct Rename
{
    const wchar_t* old_section;
    const wchar_t* old_key;
    const wchar_t* section;
    const wchar_t* key;
    Kind kind;
};

constexpr Rename k_renames[] = {
    {L"Player", L"Name", L"Player", L"Name", Kind::Text},
    {L"Network", L"Transport", L"Connection", L"Method", Kind::Method},
    {L"Network", L"JoinAddress", L"Connection", L"HostAddress", Kind::Text},
    {L"Network", L"Port", L"Connection", L"Port", Kind::Text},
    {L"Network", L"RoomCode", L"Connection", L"RoomCode", Kind::Text},
    {L"Features", L"SyncPlayers", L"Sharing", L"ShowOtherPlayers", Kind::Switch},
    {L"Features", L"ShareMoney", L"Sharing", L"ShareMoney", Kind::Switch},
    {L"Features", L"SyncTime", L"Sharing", L"ShareTime", Kind::Switch},
    {L"Features", L"ShareShelves", L"Sharing", L"ShareShelves", Kind::Switch},
    {L"Features", L"ShareWarehouse", L"Sharing", L"ShareWarehouse", Kind::Switch},
    {L"Features", L"ShareCustomers", L"Sharing", L"ShareCustomers", Kind::Switch},
    {L"Features", L"ServeHostCustomers", L"Sharing", L"ServeSharedCustomers", Kind::Switch},
    {L"Features", L"LockStations", L"Sharing", L"OnePlayerPerStation", Kind::Switch},
    {L"Features", L"LoadHostWorld", L"Sharing", L"LoadHostStation", Kind::Switch},
    {L"Features", L"NoPauseInSession", L"Game", L"KeepPlayingWhenPaused", Kind::Switch},
    {L"Features", L"ProtectClientSaves", L"Game", L"ProtectMySaves", Kind::Switch},
    {L"Features", L"ShowOverlay", L"Screen", L"ShowHud", Kind::Switch},
    {L"Features", L"NameTags", L"Screen", L"ShowNameTags", Kind::Switch},
    {L"Features", L"VerboseLog", L"Debug", L"ExtraLogging", Kind::Switch},
    {L"Features", L"HookProbe", L"Debug", L"LogMoney", Kind::Switch},
};

std::string converted(const std::string& value, Kind kind)
{
    switch (kind)
    {
    case Kind::Switch:
        return parse_switch(value).value_or(true) ? "on" : "off";
    case Kind::Method:
        return same_text(value, "enet") ? "Direct" : value;
    default:
        return value;
    }
}

// Rewrites an old file in the current layout with the same values, keeping the old one beside it.
bool migrate(const std::filesystem::path& path)
{
    if (read(path, L"Features", L"SyncPlayers") == k_missing && read(path, L"Network", L"Transport") == k_missing)
    {
        return false;
    }
    std::vector<std::pair<const Rename*, std::string>> values;
    for (const auto& rename : k_renames)
    {
        if (std::string value = read(path, rename.old_section, rename.old_key); value != k_missing)
        {
            values.emplace_back(&rename, converted(value, rename.kind));
        }
    }
    // SuppressClientLogic=2 forced hiding the game's own customers; 0 was the old default, and sharing
    // customers is now on by default.
    const bool always_hide = read(path, L"Features", L"SuppressClientLogic") == "2";

    std::error_code ec;
    auto old_copy = path;
    old_copy.replace_extension(".old.ini");
    std::filesystem::rename(path, old_copy, ec);
    if (ec)
    {
        return false;
    }
    ensure_ini(path, default_ini());
    for (const auto& [rename, value] : values)
    {
        ini_write(path, rename->section, rename->key, value);
    }
    if (always_hide)
    {
        ini_write(path, L"Debug", L"AlwaysHideOwnCustomers", "on");
    }
    return true;
}

bool env_is_one(const char* name)
{
    char* value = nullptr;
    std::size_t size = 0;
    const bool one = _dupenv_s(&value, &size, name) == 0 && value && std::string_view(value) == "1";
    std::free(value);
    return one;
}

void read_keys(const std::filesystem::path& path, Config& c)
{
    if (!ini_has_section(path, L"Keys"))
    {
        std::ofstream(path, std::ios::app) << "\n" << k_keys_section;
    }
    for (const auto& info : key_actions())
    {
        const std::string text = read(path, L"Keys", info.ini_key);
        if (text == k_missing)
        {
            continue;
        }
        if (const auto chord = parse_key(text))
        {
            c.keys[info.action] = *chord;
            continue;
        }
        std::string name;
        for (const wchar_t* ch = info.ini_key; *ch; ++ch)
        {
            name += static_cast<char>(*ch); // the names are ASCII
        }
        c.key_warnings.push_back("[Keys] " + name + "=" + text + " is not a key GSSCoop knows; using " +
                                 key_name(info.default_key));
    }
}

bool switch_on(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key, bool fallback)
{
    return parse_switch(ini_string(path, section, key, "")).value_or(fallback);
}

} // namespace

Config load_or_create_config(const std::filesystem::path& path)
{
    Config c;
    c.migrated = migrate(path);
    ensure_ini(path, default_ini());

    c.path = path;
    c.player_name = ini_string(path, L"Player", L"Name", c.player_name);
    c.colour = ini_string(path, L"Player", L"Colour", c.colour);
    c.character = ini_string(path, L"Player", L"Character", c.character);
    c.transport = ini_string(path, L"Connection", L"Method", c.transport);
    c.join_address = ini_string(path, L"Connection", L"HostAddress", c.join_address);
    const int port = ini_int(path, L"Connection", L"Port", c.port);
    c.port = (port > 0 && port < 65536) ? static_cast<std::uint16_t>(port) : std::uint16_t{7777};
    c.room_code = ini_string(path, L"Connection", L"RoomCode", c.room_code);

    c.sync_players = switch_on(path, L"Sharing", L"ShowOtherPlayers", c.sync_players);
    c.share_money = switch_on(path, L"Sharing", L"ShareMoney", c.share_money);
    c.share_stats = switch_on(path, L"Sharing", L"ShareStats", c.share_stats);
    c.sync_time = switch_on(path, L"Sharing", L"ShareTime", c.sync_time);
    c.share_shelves = switch_on(path, L"Sharing", L"ShareShelves", c.share_shelves);
    c.share_warehouse = switch_on(path, L"Sharing", L"ShareWarehouse", c.share_warehouse);
    c.share_fuel_tank = switch_on(path, L"Sharing", L"ShareFuelTank", c.share_fuel_tank);
    c.share_items = switch_on(path, L"Sharing", L"ShareItems", c.share_items);
    c.share_customers = switch_on(path, L"Sharing", L"ShareCustomers", c.share_customers);
    c.serve_host_customers = switch_on(path, L"Sharing", L"ServeSharedCustomers", c.serve_host_customers);
    c.lock_stations = switch_on(path, L"Sharing", L"OnePlayerPerStation", c.lock_stations);
    c.load_host_world = switch_on(path, L"Sharing", L"LoadHostStation", c.load_host_world);
    c.share_building = switch_on(path, L"Sharing", L"ShareBuilding", c.share_building);
    c.share_doors = switch_on(path, L"Sharing", L"ShareDoors", c.share_doors);
    c.share_vehicles = switch_on(path, L"Sharing", L"ShareVehicles", c.share_vehicles);
    c.mirror_host_values = switch_on(path, L"Sharing", L"CopyHostValues", c.mirror_host_values);
    c.replay_host_calls = switch_on(path, L"Sharing", L"RepeatHostEvents", c.replay_host_calls);
    c.no_pause_in_session = switch_on(path, L"Game", L"KeepPlayingWhenPaused", c.no_pause_in_session);
    c.protect_client_saves = switch_on(path, L"Game", L"ProtectMySaves", c.protect_client_saves);
    c.auto_update = switch_on(path, L"Game", L"AutoUpdate", c.auto_update);
    c.show_overlay = switch_on(path, L"Screen", L"ShowHud", c.show_overlay);
    c.name_tags = switch_on(path, L"Screen", L"ShowNameTags", c.name_tags);
    c.show_chat = switch_on(path, L"Screen", L"ShowChat", c.show_chat);
    read_keys(path, c);
    c.extra_logging = ini_string(path, L"Debug", L"ExtraLogging", c.extra_logging);
    c.hook_probe = switch_on(path, L"Debug", L"LogMoney", c.hook_probe);
    c.always_hide_own_customers = switch_on(path, L"Debug", L"AlwaysHideOwnCustomers", c.always_hide_own_customers);
    c.host_tools = switch_on(path, L"Debug", L"HostTools", c.host_tools) || env_is_one("GSSCOOP_HOST_TOOLS");
    c.host_tools_backup = ini_string(path, L"Debug", L"HostToolsBackup", c.host_tools_backup);
    c.net_lag_ms = std::clamp(ini_int(path, L"Debug", L"NetLagMs", 0), 0, 10000);
    c.net_loss_percent = std::clamp(ini_int(path, L"Debug", L"NetLossPercent", 0), 0, 100);
    c.net_duplicate_percent = std::clamp(ini_int(path, L"Debug", L"NetDuplicatePercent", 0), 0, 100);
    return c;
}

bool save_key(const std::filesystem::path& path, KeyAction action, const KeyChord& chord)
{
    return ini_write(path, L"Keys", key_action_info(action).ini_key, key_name(chord));
}

std::string shown_name(std::string_view configured, std::string_view steam_name)
{
    const auto trim = [](std::string_view text) {
        const auto first = text.find_first_not_of(" 	");
        return first == std::string_view::npos ? std::string_view{}
                                               : text.substr(first, text.find_last_not_of(" 	") - first + 1);
    };
    const std::string_view name = trim(configured);
    if (!name.empty() && !same_text(name, "Player"))
    {
        return std::string(name);
    }
    const std::string_view steam = trim(steam_name);
    return steam.empty() ? std::string("Player") : std::string(steam);
}

} // namespace gsscoop::platform
