#include "Config.h"

#include "common/Ini.h"

namespace gsscoop::platform
{
namespace
{

constexpr const char* k_default_ini = R"(; GSSCoop configuration. Delete this file to regenerate defaults.

[Player]
; Name shown to other players.
Name=Player

[Network]
; Auto: host over Steam and ENet at once, join over Steam for invites and ENet for an IP address.
; Steam: Steam only. ENet: direct UDP only (no Steam lobby or invites).
Transport=Auto
; Address the Join key (F8) connects to when you were not invited through Steam: the host's LAN IP,
; 127.0.0.1 for two instances on one PC, or steam:<the host's 64-bit Steam ID>.
JoinAddress=127.0.0.1
; UDP port the host listens on and clients connect to. Forward/allow it in the firewall for internet play.
Port=7777
; Hosting: players must send this code to join (empty = anyone who reaches you can join; set one when
; you forward the port for internet play). Joining: the code you send. Friends invited through Steam
; get it from the lobby, so only players joining by address need to type it. Case doesn't matter.
RoomCode=

[Features]
; Show other players as puppets and send your position (1 = on, 0 = off).
SyncPlayers=1
; One shared wallet, owned by the host. Must match on both sides (1 = on).
ShareMoney=1
; The host's clock (day and time, sun position) drives every player's game (1 = on).
SyncTime=1
; Shelf contents are shared: restocking and sales on any machine change everyone's shelves (1 = on).
ShareShelves=1
; One shared warehouse: deliveries and restocking on any machine change everyone's stock (1 = on).
ShareWarehouse=1
; One player per register and per fuel pump; others can't start one that is in use (1 = on).
LockStations=1
; The host announces its customers and their cars to clients (needed for shared customers) (1 = on).
ShareCustomers=1
; A client showing the host's customers can check them out at its register; the host pays (1 = on).
ServeHostCustomers=1
; The pause menu (Esc) keeps the shared world running while you are in a session (1 = on).
NoPauseInSession=1
; Draw the co-op status bar, messages and the player list (hold Left Alt) on screen (1 = on).
ShowOverlay=1
; Draw other players' names above their heads (1 = on).
NameTags=1
; While joined as a client, keep your own saves out of the co-op game: they are backed up when you join
; and put back before the next map loads (main menu or load game) (1 = on).
ProtectClientSaves=1
; Joining loads the host's save first, so the building, upgrades, trash and progress are the host's.
; Your own saves are backed up and put back when you leave. Needs a save of your own to start from (1 = on).
LoadHostWorld=1
; Extra log lines in UE4SS.log (1 = on).
VerboseLog=0
; Debug: log every money change and customer payout with its values (1 = on).
HookProbe=0
; Skip host-only game logic (customer spawning and hourly events) so only the host decides it.
; With 1, a client shows the host's customers and cars instead of its own, and serves them at registers
; and pumps. With 0, each player gets their own customers.
; 0 = never, 1 = while joined as a client, 2 = always (to test on one instance without a session).
SuppressClientLogic=1
)";

} // namespace

Config load_or_create_config(const std::filesystem::path& path)
{
    ensure_ini(path, k_default_ini);

    Config c;
    c.path = path;
    c.player_name = ini_string(path, L"Player", L"Name", c.player_name);
    c.transport = ini_string(path, L"Network", L"Transport", c.transport);
    c.join_address = ini_string(path, L"Network", L"JoinAddress", c.join_address);
    const int port = ini_int(path, L"Network", L"Port", c.port);
    c.port = (port > 0 && port < 65536) ? static_cast<std::uint16_t>(port) : std::uint16_t{7777};
    c.room_code = ini_string(path, L"Network", L"RoomCode", c.room_code);
    c.sync_players = ini_int(path, L"Features", L"SyncPlayers", 1) != 0;
    c.share_money = ini_int(path, L"Features", L"ShareMoney", 1) != 0;
    c.sync_time = ini_int(path, L"Features", L"SyncTime", 1) != 0;
    c.share_shelves = ini_int(path, L"Features", L"ShareShelves", 1) != 0;
    c.share_warehouse = ini_int(path, L"Features", L"ShareWarehouse", 1) != 0;
    c.lock_stations = ini_int(path, L"Features", L"LockStations", 1) != 0;
    c.share_customers = ini_int(path, L"Features", L"ShareCustomers", 1) != 0;
    c.serve_host_customers = ini_int(path, L"Features", L"ServeHostCustomers", 1) != 0;
    c.no_pause_in_session = ini_int(path, L"Features", L"NoPauseInSession", 1) != 0;
    c.show_overlay = ini_int(path, L"Features", L"ShowOverlay", 1) != 0;
    c.name_tags = ini_int(path, L"Features", L"NameTags", 1) != 0;
    c.protect_client_saves =ini_int(path, L"Features", L"ProtectClientSaves", 1) != 0;
    c.load_host_world = ini_int(path, L"Features", L"LoadHostWorld", 1) != 0;
    c.verbose_log = ini_int(path, L"Features", L"VerboseLog", 0) != 0;
    c.hook_probe = ini_int(path, L"Features", L"HookProbe", 0) != 0;
    c.suppress_client_logic = ini_int(path, L"Features", L"SuppressClientLogic", 1);
    return c;
}

} // namespace gsscoop::platform
