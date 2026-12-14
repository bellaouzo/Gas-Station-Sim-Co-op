# Gas Station Simulator Co-op

Play **Gas Station Simulator** together: one station, one wallet, the same customers. A [UE4SS](https://github.com/UE4SS-RE/RE-UE4SS) mod for the Steam version of the game (Unreal Engine 4.27).

[![Latest release](https://img.shields.io/github/v/release/bellaouzo/Gas-Station-Sim-Co-op?include_prereleases&label=release)](https://github.com/bellaouzo/Gas-Station-Sim-Co-op/releases)
[![UE4SS v4.0.0](https://img.shields.io/badge/UE4SS-v4.0.0-blue)](https://github.com/UE4SS-RE/RE-UE4SS)

**[Install](#install)** | **[Play together](#play-together)** | **[What syncs](#what-syncs)** | **[Settings](#settings)** | **[Troubleshooting](#troubleshooting-and-faq)** | **[Contributing](#for-contributors)** | **[Changelog](CHANGELOG.md)**

<!-- Screenshot idea: two players at the same register, or the host and a client side by side,
     with the co-op status bar and a name tag in view. Save it under docs/images/ and link it here. -->

**Status: beta (0.6.0-beta).** Hosting and joining work over Steam or a direct address, co-op worlds keep their own saves, and nearly all of the base game is shared (see [What syncs](#what-syncs)). Players can chat, mark things for each other and pick their own colour and character, and the mod updates itself from the main menu. DLC content isn't synced yet. Tested with two players; up to four can connect.

> [!WARNING]
> This is a beta. Back up your saves and expect bugs.

## Install

Every player needs Gas Station Simulator on Steam, on the game build in [Compatibility](#compatibility), and the **same GSSCoop version**. Do this on every player's PC:

1. **Install UE4SS v4.0.0.** Download `UE4SS_v4.0.0.zip` from [UE4SS releases](https://github.com/UE4SS-RE/RE-UE4SS/releases) and extract it into `...\Gas Station Simulator\GSS2\Binaries\Win64\`, next to `GSS2-Win64-Shipping.exe`.
2. **Hide the UE4SS window at start.** In `ue4ss\UE4SS-settings.ini`, set `GuiConsoleVisible = 0`. Otherwise the Steam overlay and invites open on that window instead of the game. Ctrl+O still opens it.
3. **Install GSSCoop.** Download `GSSCoop-<version>.zip` from [Releases](https://github.com/bellaouzo/Gas-Station-Sim-Co-op/releases) and extract it into `Win64\ue4ss\Mods\`.
4. **Turn it on.** Add `GSSCoop : 1` to `ue4ss\Mods\mods.txt`, above the `Keybinds` line.
5. **Set your name (optional).** Start the game once, then set `Name` in `ue4ss\Mods\GSSCoop\config\GSSCoop.ini` or in the **Co-op** tab of the UE4SS window (Ctrl+O). `Player` uses your Steam name.

<details>
<summary>What the game folder looks like afterwards</summary>

```text
GSS2\Binaries\Win64\
    GSS2-Win64-Shipping.exe
    dwmapi.dll
    ue4ss\
        UE4SS-settings.ini
        Mods\
            mods.txt
            GSSCoop\
                dlls\main.dll
                ui\                  (the HUD icons)
                collect-logs.ps1
                config\GSSCoop.ini   (after the first start)
```

</details>

Building from source instead? See [docs/BUILDING.md](docs/BUILDING.md).

## Play together

The buttons are in the game's main menu. The **Co-op** tab of the UE4SS window (Ctrl+O) has the same choices.

| How | Host | Join |
|---|---|---|
| **Steam friends** | **Host co-op**, pick a world, then **Host: invite Steam friends** (or **F6** in game). | **Join co-op**, then **Join a Steam friend**, or accept the invite. |
| **Room code** | **Host co-op**, pick a world, then **Host: room code**. The 6-character code is shown and copied. | **Join co-op**, then **Join with a room code**. |
| **Direct address** | Host either way; the host also listens on UDP 7777. | Set `HostAddress` and press **F8**. See [Without Steam](#without-steam). |

- **Hosting** happens in a co-op world, kept apart from your single-player saves (see [Co-op worlds](#co-op-worlds)). **F6** in a single-player game hosts that game as it is.
- **Steam** connects through Valve's relay, so nobody needs to open ports. A room code works for anyone, friend or not.
- **Joining** downloads and loads the host's station. You don't need a save of your own, and your own saves are put back when you leave (see [Your saves](#your-saves)).

### Starting a new game together

1. The host picks **Host co-op**, **New world**, **Start a new game** and a map. The intro plays and the invite dialog opens.
2. The friend joins from the main menu. Their game starts a new game too, so both watch the intro.
3. After the intro, the friend loads the host's world and you play the tutorial together. Either player can do each step.

### Leaving and dropping out

- **To leave,** press F6 or F8 again, or **Leave** in the Co-op tab.
- **When the host leaves** or crashes, everyone else goes back to the main menu with their own saves back. The world belongs to the host and isn't kept on clients. There is no host migration: nobody else can take over the session. The host loads the world again and everyone rejoins; each player's spot, tools and trunk cards come back with it, from the host's last save.
- **If your connection drops,** the host keeps your slot for 5 minutes. Your game tries to rejoin every 15 s and puts you back where you were (Esc to give up). After a crash, start the game and join the same host within 5 minutes.

### Keys and screen

The keys below are the defaults. Change them on the main menu's **Co-op keys** screen, under **Keys** in the Co-op tab, or under `[Keys]` in `GSSCoop.ini`.

| Key or place | What it does |
|---|---|
| Top centre | Status bar (with the room code when hosting by code), and messages for joins, leaves and errors. |
| Over players | Names above other players, and a marker at the screen edge for players out of view. |
| **Left Alt** (hold) | Player list with ping. |
| **F6** | Host: open Steam's invite dialog. Press again to end the session. |
| **F8** | Join `HostAddress` without Steam. Press again to end the session. |
| **Ctrl+O** | The UE4SS window. Its **Co-op** tab hosts, joins, leaves, sets your name and room code, and lets the host kick players. |
| **Y** | Chat: type a line, Enter sends it to everyone, Esc cancels. Recent lines show bottom left. |
| **F** on a vehicle another player drives | Ride along on it; press again to get off. |
| **Middle mouse** | Put a marker on what you look at, for every player. Press it looking at the sky to take it away. |
| **Shift+F6** | Write the session's state to the log, for bug reports. |
| Main menu: **Co-op look** | Pick your colour and character. Each click moves to the next choice; saved at once. |
| Main menu: **Co-op keys** | Change the co-op keys: pick one, press the new key (Esc cancels). Saved at once, no restart. A key already used by another co-op key or by the game gets a warning. |

### Without Steam

For LAN play, or two copies of the game on one PC:

- Put the host's IP in `HostAddress` under `[Connection]` in `GSSCoop.ini`, and press **F8** in game. `Method=Direct` turns Steam off.
- The host allows UDP 7777 through the firewall, and forwards it on the router for internet play.
- A host open to the internet should set a `RoomCode`, so only players with the code can join.

## Your saves

### Co-op worlds

**Host co-op** opens the list of your co-op worlds, newest first, each with its map, day, money and who played it last.

- **New world** starts a new game, or copies one of your single-player saves into a new world (the original isn't changed).
- Click a world to host it, rename it or delete it.
- Each world is a folder in `%LOCALAPPDATA%\GSS2\Saved\GSSCoop\worlds\` holding its save, its players' records and its details. Every save in the world goes there.
- Your single-player saves are backed up while a world is loaded and put back when you leave it, so Continue and Load only ever show them.

### When you join

Joining never loses your own saves. They are backed up when you join and put back when you leave.

- Anything the game saves while you're joined goes to `%LOCALAPPDATA%\GSS2\Saved\GSSCoop\set-aside\` instead of over your saves.
- If the game closes mid-session, the backup is put back the next time you start it.
- Quick load (F9) is off for clients while joined.
- Turn this off with `ProtectMySaves=off`.

## What syncs

Current as of protocol 48. Everything is on by default; see [Switches](#switches) to turn parts off.

**The session**
- **The station:** joining loads the host's save, so the building, stock, trash and quest progress start out as the host's.
- **Your own place in it:** the host keeps where you were, your tools (and the one in your hand), your trunk cards, your jerry can's fuel and what you were holding. After a dropped connection or crash, or in a later session of the same world, you come back with them.
- **Players:** you see each other walk around and use tools, and you bump into each other instead of walking through. Picking up, stocking shelves, throwing, emptying bins, bagging litter, using doors and switches, scanning at the register and fuelling play an animation on that player. Press the marker key (middle mouse) to mark what you look at: everyone sees it for a few seconds with your name and what it is (a shelf and its goods, a pump, a car, a customer, trash).
- **How players look:** each player picks a colour and a character (**Co-op look** on the main menu, the Co-op tab, or `GSSCoop.ini`). The colour marks them on name tags, in the player list, on their markers and on their character's top, and players left on Auto never share a colour. Changes show for everyone at once, joiners included.
- **Chat:** press Y, type and press Enter; every player sees the line, sent through the host. Joins and leaves show there too.
- **Time:** everyone follows the host's clock, day and sun. The pause menu doesn't stop the shared world.
- **Quests and the tutorial:** one shared quest line. Either player can do a step, and rewards are paid once. Cutscenes, phone calls and story scenes play for everyone.
- **Challenges, mail, popularity and unlocks:** follow the host, with the same timers, read mail and level for everyone.
- **Desync check:** every 10 s the host compares the important state (money, time, shelves, the warehouse, the fuel tank and the loaded parts of the map), and anything that drifted is sent again.

**Customers and money**
- **Customers and their cars:** the host's game spawns them and everyone sees the same ones. Any player can serve them at a register, pump, car wash or garage lift; the host pays once.
- **Money:** one wallet. Payments and pump tips show their popup on every screen.
- **Loans:** take or pay one back on any PC. The deadline runs on the host, and the loan biker's visit plays for everyone.
- **Stats:** the station's totals and PC charts are the host's, and every player's sales and orders count in them. Your own checkouts and fills count in your own stats and achievements, and toward the host's challenges.
- **Achievements:** each player earns them on their own PC, as in single player. Buying a building upgrade, a decoration or a camper, or ordering the garbage truck, gives its achievement to whoever made the purchase once the host accepts it. When you load or join a world, the game also grants achievements for what is already there (building levels, popularity, campers, finished story steps), so a joining player can pick some of those up from the host's station.
- **Trunks:** each trunk is looted once, by whoever gets there first. A failed lockpick sets off the alarm for everyone.
- **Collectible cards:** each of the five cards hidden around the map can be found once per world. Whoever picks it up keeps it in their own collection, and it disappears for everyone. Cards a client buys in the PC card shop are paid once from the shared wallet and kept when they rejoin.
- **Events:** sandstorms, tourist buses, Dennis the graffiti artist, Elvis's night walk and the warehouse thief come from the host's game. When the thief robs the warehouse, every player sees the same note of what he took.
- **Lottery machine:** one round at a time; anyone can press its buttons, and the stake and payout happen once.
- **Workers:** the host's workers show on every machine, and any player can hire and manage them from the PC.

**Shop, stock and fuel**
- **Shelves and warehouse:** one set of stock for everyone.
- **Deliveries:** one truck arrives for everyone, and the first player to grab the pallet carries it. Any player can order.
- **Things in hand:** products, trash and bags move with whoever holds them and land where they were thrown. One player holds each thing at a time.
- **Registers and pumps:** one player at a time. Others see the belt, the scanned items and the litres.
- **Fuel:** one price and one station tank. Tankers fill it for everyone.
- **Tools and key items:** a tool bought on the PC goes to every player. The tutorial's jerry can, lockpick and warehouse key go to every player when one picks them up.

**Building and upkeep**
- **Upgrades and purchases:** paid once from the shared wallet, and seen by everyone, players who join later too.
- **The hammer:** placing and moving shelves and decorations, swapping walls, doors and windows, the roof, floors, queue points and register looks all change for everyone.
- **Wall paint:** walls look the same for everyone. A client's station painting order (PC Services tab) goes through the host: charged once, and the host's painters come for everyone.
- **Doors, switches and power:** follow the host's game, whoever clicks them.
- **Trash and dirt:** litter, footprints, bins and graffiti are the same for everyone, and cleaning one cleans it everywhere, including a bin emptied with the vacuum gun. Trash a broom pushes ends up in the same place for everyone.
- **Airbrush stickers:** stickers sprayed with the airbrush show for everyone, and removing one removes it everywhere.
- **Sticker designs:** a design bought in the airbrush picker is unlocked for everyone and kept in the host's world. Favourites stay your own.
- **Car wash:** the same water pressure, cars and dirt for everyone. Others see the pistol in your hands and its spray.
- **Garage repairs:** the same broken parts and lifts for everyone. Others see the pieces you're fitting.
- **Rudy the digger:** one driver at a time. Everyone sees it drive and dig, with its lights, sound, exhaust and overheat glow, and the dunes it digs. Its fuel is shared.
- **Riding along:** press interact on Rudy while another player drives it to stand on its tracks (two spots, one each side); press it again to get off. The host decides who gets a spot.

### Switches

Each switch goes under `[Sharing]` in `GSSCoop.ini` (except `KeepPlayingWhenPaused`, under `[Game]`).

| What | Setting |
|---|---|
| Load the host's station when you join | `LoadHostStation` |
| See other players, what they do at registers, pumps and the garage, and their markers | `ShowOtherPlayers` |
| The host's clock and day | `ShareTime` |
| The pause menu doesn't stop the game | `KeepPlayingWhenPaused` |
| One wallet, and loans | `ShareMoney` |
| Station totals and charts | `ShareStats` |
| Shelves | `ShareShelves` |
| Warehouse | `ShareWarehouse` |
| The station's fuel tank | `ShareFuelTank` |
| Products, trash and tools in hand | `ShareItems` |
| The host's customers, cars, events, trash, workers, car wash, garage and lottery (off: each player gets their own customers) | `ShareCustomers` |
| Station painting order (PC Services) | `ShareCustomers` |
| Serving the host's customers from a client | `ServeSharedCustomers` |
| One player per register and pump | `OnePlayerPerStation` |
| Upgrades, purchases, hammer edits and wall paint | `ShareBuilding` |
| Doors, levers, switches and station power | `ShareDoors` |
| Rudy the digger | `ShareVehicles` |
| Riding along on Rudy | `ShareVehicles` |
| Host values with no switch of their own: popularity, fuel prices, mail, tools for sale, worker tabs | `CopyHostValues` |
| Host events with no switch of their own, such as customer reactions and price changes | `RepeatHostEvents` |

### Not synced yet

- **The airport fuel tank** and its orders.
- **Clients' stats and achievements in saves.** Each player's spot, tools and trunk cards are kept with the host's world, but personal stats and achievements stay on each player's own PC. A pallet you were carrying isn't given back; its goods go to the warehouse.
- **Towy (DLC).** Only the seat and the pose sync, untested. DLC content in general isn't synced.

## Compatibility

| GSSCoop | Game build (Steam) | UE4SS | Protocol |
|---|---|---|---|
| main (unreleased) | 22000268 | v4.0.0 (`30afe5ff`) | 48 |
| 0.6.0-beta | 22000268 | v4.0.0 (`30afe5ff`) | 47 |
| 0.5.0-beta | 22000268 | v4.0.0 (`30afe5ff`) | 46 |
| 0.4.0-alpha | 22000268 | v4.0.0 (`30afe5ff`) | 38 |
| 0.3.0-alpha | 22000268 | v4.0.0 (`30afe5ff`) | 37 |
| 0.2.0-alpha | 22000268 | v4.0.0 (`30afe5ff`) | 30 |
| 0.1.0-alpha | 22000268 | v4.0.0 (`30afe5ff`) | 23 |

The host turns away a different protocol, mod version or game build with a message. Different DLCs are allowed, with a warning.

## Settings

Settings live in `ue4ss\Mods\GSSCoop\config\GSSCoop.ini`, created on the first start. Each one has a comment explaining it, and switches take `on` or `off`. Delete the file to get the defaults back.

| Setting | Section | What it does |
|---|---|---|
| `Name` | `[Player]` | Your name for the other players. `Player` uses your Steam name. |
| `Colour`, `Character` | `[Player]` | How the other players see you. `Colour`: `Auto`, `Orange`, `Blue`, `Pink`, `Lime`, `Purple`, `Teal`, `Yellow` or `Red` (Auto gets one nobody else has). `Character`: `Auto`, `Hoodie`, `Tshirt`, `Party` or `Top`. Also on the main menu's **Co-op look** screen and in the Co-op tab. |
| `Method` | `[Connection]` | `Auto` (Steam and direct), `Steam`, or `Direct` (IP address only). |
| `HostAddress` | `[Connection]` | The host to join with F8, without Steam. |
| `Host`, `Join`, `PlayerList`, `WriteState`, `Mark`, `Chat` | `[Keys]` | The co-op keys: F6, F8, LeftAlt (hold), Shift+F6, MiddleMouse and Y by default. A key name such as `K`, `Insert`, `Numpad5` or `Mouse4`, with `Ctrl+`, `Shift+` or `Alt+` in front for a combination. `None` turns a key off; a name that isn't understood gets the default. |
| `Port` | `[Connection]` | The UDP port to host on and connect to. 7777 by default. |
| `RoomCode` | `[Connection]` | Hosting: only players with this code can join. Joining: the host's code. |
| `AutoUpdate` | `[Game]` | Look on GitHub for a newer GSSCoop when the game starts and offer it on the main menu. Nothing is downloaded until you press Update. |
| `ProtectMySaves` | `[Game]` | Back up your saves when you join, and put them back when you leave. |
| `ShowHud`, `ShowNameTags` | `[Screen]` | The status bar, messages and player list, and the names above players. |
| `ShowChat` | `[Screen]` | Text chat: the chat lines on screen and the Chat key. Needs `ShowHud`. |

The sharing switches are in [Switches](#switches). Your name, colour, character, room code and connection method can also be set in the **Co-op** tab (Ctrl+O).

## Troubleshooting and FAQ

<details>
<summary><b>The Steam overlay or invite dialog opens on the wrong window</b></summary>

Set `GuiConsoleVisible = 0` in `ue4ss\UE4SS-settings.ini` ([Install](#install) step 2).

</details>

<details>
<summary><b>Joining waits for the intro</b></summary>

When the host has just started a new game, its world is sent once its intro ends (about a minute). From the main menu you watch the intro too.

</details>

<details>
<summary><b>I can't reach the host</b></summary>

You get a message after about 5 s (direct) or 15 s (Steam). Check that both players have the same GSSCoop version and game build ([Compatibility](#compatibility)). Over Steam, nobody needs to open ports. For a direct address, the host must allow and forward UDP 7777.

</details>

<details>
<summary><b>Where did my saves go?</b></summary>

They come back when you leave the host's session. Saves made while you were joined are in `%LOCALAPPDATA%\GSS2\Saved\GSSCoop\set-aside\`. If the game closed mid-session, start it again and the backup is put back.

</details>

<details>
<summary><b>How many players can play?</b></summary>

Up to four can connect. Only two-player sessions have been tested.

</details>

<details>
<summary><b>Something changed on the host but not for me</b></summary>

Check [Not synced yet](#not-synced-yet).

</details>

### Updating

When a newer GSSCoop is out, the main menu and the Co-op tab show an **Update** button. It downloads the release zip from GitHub, checks its size and SHA-256, and replaces only the GSSCoop mod files; your `GSSCoop.ini`, keys, `mods.txt`, worlds and logs are left alone. Restart the game to finish. The old files are kept in `%LOCALAPPDATA%\GSS2\Saved\GSSCoop\updates\backup-<version>\` if you need to go back. If a release changes UE4SS itself, the game tells you to install that zip by hand. `AutoUpdate=off` turns the check off.

When a join is refused because the versions differ, the message says which side has the older GSSCoop.

### Reporting a problem

Your GSSCoop version is in the bottom left of the main and pause menus, and in the player list footer (Left Alt). Put it in the report. If the game crashed, run `collect-logs.ps1` before starting the game again, so the zip includes the crash dump.

1. If something is out of step (shelf stock, for example), press **Shift+F6** on every machine while it's wrong.
2. Right-click `ue4ss\Mods\GSSCoop\collect-logs.ps1` and choose *Run with PowerShell*. It puts `gsscoop-logs-<date>.zip` on your Desktop.
3. Attach the zip to a new [issue](https://github.com/bellaouzo/Gas-Station-Sim-Co-op/issues) with the steps that led to the problem.

For more detail in the logs, set `ExtraLogging=on` under `[Debug]` (or a list of parts, such as `shelves,warehouse,locks`).

## Uninstall

Delete `ue4ss\Mods\GSSCoop\` and its line in `mods.txt`. To remove UE4SS too, delete `dwmapi.dll` and `ue4ss\`, or use Steam's *Verify integrity of game files*.

## For contributors

GSSCoop is a C++ UE4SS mod with its own host-authoritative sync layer over ENet and Steam (see [ADR 0001](docs/adr/0001-custom-sync-layer.md)).

```powershell
.\scripts\build.ps1 -Tests          # off-game unit tests
.\scripts\build.ps1                 # GSSCoop.dll
.\scripts\deploy.ps1 -Mod GSSCoop   # copy it into the game
```

| Doc | What's in it |
|---|---|
| [BUILDING.md](docs/BUILDING.md) | Tools, submodules, building, testing two instances, checks and packaging. |
| [CRASHES.md](docs/CRASHES.md) | Reading crash reports and dumps from players. |
| [RESEARCH-TOOLS.md](docs/RESEARCH-TOOLS.md) | UE4SS dumps, FModel, GSSTracer and CoopProbe for finding out how the game works. |
| [GAME-UPDATE.md](docs/GAME-UPDATE.md) | What to check and update when Steam updates the game. |
| [UE4SS-UPGRADE.md](docs/UE4SS-UPGRADE.md) | Moving the mod to a new UE4SS release. |
| [ARCHITECTURE.md](docs/ARCHITECTURE.md) | How the mod is put together. |
| [CONVENTIONS.md](docs/CONVENTIONS.md) | Repo layout, size limits, C++ style and mod practices. |
| [protocol.md](docs/protocol.md) | The wire format and protocol version. |
| [systems/](docs/systems/README.md) | One page per game system, with the details of what syncs and how, and [ADDING.md](docs/systems/ADDING.md) for syncing a new one. |
| [CHANGELOG.md](CHANGELOG.md) | What changed in each version. |

### Repo layout

| Path | What it is |
|---|---|
| `mod/GSSCoop/` | The UE4SS C++ mod. Layers: `src/core` (pure), `net` (ENet and Steam), `platform` (config, saves, Steamworks) and `game` (UE4SS). |
| `mod/common/` | Code shared by the C++ mods: clock, window focus, INI helpers. |
| `mod/GSSTracer/` | A research C++ mod that logs which game functions run when you do something. |
| `mod/tests/` | Off-game unit tests for every mod's pure code. |
| `mod/CoopProbe/` | The UE4SS Lua research mod used for the feasibility spike and the dumps (see `docs/findings.md`). |
| `external/` | Pinned submodules: RE-UE4SS v4.0.0 and ENet v1.3.18. Never edit these. |
| `scripts/` | `build`, `deploy`, `package`, `launch-two`, `smoke-test`, `check-size`, `check-repo`, `check-hooks`, `check-log`, `check-exe`, `diff-dumps`, `compare-probe`, `net-override`, `collect-logs`, `dump-game`, `new-system` |
| `docs/` | Building, research tools, architecture, conventions, protocol, findings, system pages, ADRs |
