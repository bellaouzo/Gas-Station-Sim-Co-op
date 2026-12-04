# Gas Station Simulator Co-op

A co-op mod for **Gas Station Simulator** (Steam app 1149620, Unreal Engine 4.27), built on [RE-UE4SS](https://github.com/UE4SS-RE/RE-UE4SS).

**Status: alpha (0.2.0-alpha).** The base works: players can host and join over Steam (invite or room code) or a direct address, load the host's station, and share customers, money, time, shelves and the warehouse. It has only been tested with two players so far (up to four can connect), and not everything syncs yet (see [What syncs](#what-syncs)). Back up your saves and expect bugs. See `docs/ARCHITECTURE.md` for how it works and `docs/CONVENTIONS.md` for how the repo is organized.

## What syncs

Current as of protocol 31. Each row can be switched off in `GSSCoop.ini` with the setting in its last column.

| What | How it works | Setting |
|---|---|---|
| The station itself | Joining loads the host's save first, so the building, repairs, upgrades, decorations, trash, stock and quest or tutorial progress start out as the host's. Your own saves are backed up and put back when you leave. Changes made after that aren't synced yet (see below). | `LoadHostStation` |
| Player positions | Remote players show up as characters that walk where they walk, in a look no customer uses. Each player gets a fixed look by player id. A pump nozzle another player holds moves with them, sits in the car while they fuel and goes back to the pump when they put it down. | `ShowOtherPlayers` |
| Customers | The host's game spawns every customer and car. Clients show the same ones, walking, driving and animating like the host's (walk-ins included), and know what each is doing and in what order they reached each station. A client can check out the host's customers at its register and fuel them at a pump; the host pays and the customer reacts and leaves on both screens. While a client checks out a host customer, the host's game marks that customer as being served by the client. The money for a client's fuel fill still comes from the client's game, capped by the host at twice the litres times its own price. With `ShareCustomers=off` each player gets their own customers instead. | `ShareCustomers`, `ServeSharedCustomers` |
| Money | One wallet for the session, owned by the host. Sales and purchases on any machine show for everyone. | `ShareMoney` |
| Time of day | The host's clock, day and sun. Clients snap to it when 2 or more game minutes off. | `ShareTime` |
| Shelves | Restocking, placing items by hand and sales change the same shelves for everyone. | `ShareShelves` |
| Warehouse | Unloading a delivery or taking stock out changes one shared warehouse. | `ShareWarehouse` |
| Deliveries | The host's products truck arrives for everyone. Any player can open its doors, and one player takes the pallet: the first to click the crate gets it and carries it to the warehouse, and everyone sees it carried. The goods are counted once, even if the carrier leaves. A client's own order goes to the host, which sends a truck for it (straight into the warehouse if none comes within 90 s). While a truck is on the road a client can't order, and is told so. | `ShareCustomers`, `ShareWarehouse` |
| Products in hand | A product someone takes off a shelf or out of stock moves with them on everyone's screen, and when they drop or throw it, it lands where it landed for them. Anyone can pick it up again, but only one player can hold it at a time. | `ShareItems` |
| Upgrades and bought areas | Building upgrades from the PC tech tree happen in the host's game, paid once from the shared wallet, and everyone sees the new level, its rooms and its cutscene. Sectors, decorations and campers bought on the PC show for everyone with their sublevels. A player who joins later gets the host's current levels and areas, even ones bought since the host's last save. A client's decoration and camper purchases are paid by the host, once, even if two players buy at the same moment; purchases the host can't check (workshops, warehouses, decorations needing blueprint items) still run in the client's game and are copied to the host. | `ShareBuilding` |
| Fuel prices | One fuel price for everyone. Any player can change it on a price board: a client's change is made by the host's board, so the pumps close and reopen only in the host's game. Every player's price signs show the price in use, and clients are brought back to the host's prices every second. | `CopyHostValues`, `RepeatHostEvents` |
| Fuel tank | One station fuel tank for everyone. Fuelling a car drains it on every screen, and a tanker fills it for everyone. A client can open the tank's valve for the host's tanker and sees its hose and pour. A client's own fuel order goes to the host, which sends a tanker for it (straight into the tank if none comes within 90 s). The airport tank isn't shared. | `ShareFuelTank` |
| Doors and switches | The warehouse door lever, the warehouse side door, the station's open sign, the car wash levers and the sewer doors and switches follow the host's game. A client's click is made by the host's own door or lever, so a delivery truck drives in whoever opens the warehouse. A locked side door is unlocked for everyone by whichever player has the key. | `ShareDoors` |
| Quests | The host's quest lines, objectives and counts show for everyone. A client's own progress on a player objective (buying, clearing trash, reading a mail) is made in the host's game, and rewards are paid once, by the host. Customers served by a client count once, through the host's game. Always on. | none |
| Tools in hand | The tool another player holds (trash bag, broom, jerry can, hammer and the rest) shows in their character's right hand, and moves when they use it (sweeping, painting, hammering). Only its look is shared. | `ShareItems` |
| Trash and dirt | Litter, footprints and other dirt, and full trash bags, are the host's: everyone sees the same pieces and the same dirt meters, and cleaning one up removes it for everyone. Trash and bags in hand show for everyone like products. Trash bins show the same fill for everyone and can only be emptied once. Graffiti looks the same everywhere, and painting over it removes it for everyone. | `ShareCustomers` |
| Wall paint | Painting a wall with the roller, plain, metallic or wallpaper, shows on every machine, whoever paints it. The host keeps each wall side's colour and paint wear, and a player who joins later gets the current colours. | `ShareBuilding` |
| Placing shelves and decorations | Shelves and decorations placed, moved or stored with the hammer show for everyone at the same spot, whoever did it; a client's placing is done by the host. Only the final spot syncs, not the preview while you aim. A moved shelf keeps its stock. A player who joins later gets the current layout. | `ShareBuilding` |
| Trunk loot | Clients see the same loot, money and lock in the trunks of the host's cars, and can pick and loot them. Each trunk is looted once, by whoever gets there first; its money goes into the shared wallet once. | `ShareCustomers` |
| Random events | The host's sandstorm reaches clients, with its sand ruins in the same places, and a ruin dug away on the host goes for everyone. Tourist buses come as the host's customers. Clients never roll their own events. | `ShareCustomers` |
| Popularity | The host's popularity level and progress, copied every second. The number by the cash on a client's HUD follows it. | `CopyHostValues` |
| Registers and pumps | One player at a time per register and per pump. | `OnePlayerPerStation` |
| Pausing | The pause menu (ESC) no longer stops the shared world while you're in a session. | `KeepPlayingWhenPaused` |

**Not synced yet:**
- **What tools do.** Other players' tools show in their hands and move when used, but tool effects beyond trash, dirt and wall paint stay in the user's own game.
- **Airport fuel tank and airport fuel orders.** Only the gas station tank is shared.
- **The graffiti artist.** The graffiti itself is shared, but the artist isn't.
- **Employees, extra features, walls changed with the hammer, and hiding owned decorations** done during a session. A joining player gets the state from the host's save, so anything done since the host's last save (or autosave) is missing for them until the next join.
- **Saves.** The host's save doesn't record co-op state yet. Clients' own saves are protected (see Playing), and quick load (F9) is off for them while joined.

## Compatibility

| GSSCoop | Game build (Steam) | UE4SS | Protocol |
|---|---|---|---|
| main (unreleased) | 22000268 | v4.0.0 (`30afe5ff`) | 31 |
| 0.2.0-alpha | 22000268 | v4.0.0 (`30afe5ff`) | 30 |
| 0.1.0-alpha | 22000268 | v4.0.0 (`30afe5ff`) | 23 |

Both players need the **same GSSCoop version and game build**; the host turns away a different protocol, mod version or game build with a message. Different DLCs are allowed, with a warning, but DLC content isn't synced.

## Playing

1. **Install UE4SS v4.0.0.** Download the `UE4SS_v4.0.0.zip` release and extract it into `...\Gas Station Simulator\GSS2\Binaries\Win64\`, next to `GSS2-Win64-Shipping.exe`. In `ue4ss\UE4SS-settings.ini`, set `GuiConsoleVisible = 0`. Otherwise the UE4SS window opens before the game's and the Steam overlay (Shift+Tab, invites) shows up on it instead of the game. Ctrl+O still opens it when you need it.
2. **Install GSSCoop:**
   - Download `GSSCoop-<version>.zip` from [Releases](https://github.com/bellaouzo/Gas-Station-Sim-Co-op/releases) and extract it into `Win64\ue4ss\Mods\`, so that you have `ue4ss\Mods\GSSCoop\dlls\main.dll` next to the `ui` folder (the HUD icons) and `collect-logs.ps1`.
   - Add the line `GSSCoop : 1` to `ue4ss\Mods\mods.txt`, above the `Keybinds` line.
   - Developers can do both with `.\scripts\deploy.ps1 -Mod GSSCoop` instead.
3. **Set your name.** Start the game once to generate `ue4ss\Mods\GSSCoop\config\GSSCoop.ini` and set `Name`, or set it in the **Co-op** tab of the UE4SS window (Ctrl+O).
   - Every setting in the file has a line explaining it, and switches take `on` or `off`.
   - A file from 0.1.0-alpha is moved to the current names on the next start, with your values kept. The old one stays beside it as `GSSCoop.old.ini`.
4. **Host.** Press **Host co-op** in the main menu, then pick how others get in. Both load your latest save and start hosting.
   - **Host: invite Steam friends** opens Steam's invite dialog. In game, **F6** does the same.
   - **Host: room code** shows a 6-character code at the top of the screen and copies it to the clipboard. Anyone with the code can join over Steam, friend or not, with no ports to open.
5. **Join.** Press **Join co-op** in the main menu, then:
   - **Join a Steam friend** finds a friend who is hosting and joins them. Accepting a Steam invite, or **Join game** in the Steam friends list, works too.
   - **Join with a room code** shows a box: type the host's code and press **Join**.
   - The Co-op tab of the UE4SS window (Ctrl+O) has the same choices.
   - **You need a save of your own** (any save on the same map; a new game that has saved once is enough). Joining downloads the host's save, puts it in place of yours, goes to the main menu if you're in game, and loads it with Continue, so you see the host's station. Without a save you get a message saying so.
   - Steam connects you through Valve's relay, so nobody needs to open ports.
   - **Without Steam (LAN, or two instances on one PC):** set the host's IP as `HostAddress` under `[Connection]`, and press **F8** in game. The host must allow UDP 7777 through the firewall, and forward it on their router for internet play. `Method=Direct` turns Steam off.
   - **Room code:** a host whose port is open to the internet should set `RoomCode` in `GSSCoop.ini` (or **Room code** in the Co-op tab); then only players who enter the same code can join or download the save. Friends joining through Steam get it automatically. Letter case doesn't matter.
   - Press F6 or F8 again, or **Leave** in the Co-op tab, to end the session.
   - If the host can't be reached, you get a message after about 5 s (ENet) or 15 s (Steam). If a game closes, the others see it right away; a crash or a dropped connection takes 5 to 10 s.
   - **When the host leaves** (stops hosting, goes to the main menu, loads another save, closes the game, crashes or loses its connection), every client gets a message saying so and is sent back to the main menu with its own saves back in place, since the world it was in is the host's and won't be kept.
   - **On screen:** a status bar at the top centre (with the room code when hosting by code), messages for joins, leaves and errors under it, and names above other players, with a marker at the screen edge for players out of view. Hold **Left Alt** for the player list with ping. The host can kick from the Co-op tab.
6. **Your own saves are safe as a client.** Joining backs up your saves before the host's save is written over them, and they are put back when you leave and again before the next map loads.
   - Anything the game saves while you're joined, or after you leave but before you return to the menu or load a save, is moved to `%LOCALAPPDATA%\GSS2\Saved\GSSCoop\set-aside\` rather than deleted.
   - If the game closes mid-session, the backup is put back the next time you start it with GSSCoop installed.
   - Turn it off with `ProtectMySaves=off` in `GSSCoop.ini`.
   - Two instances on one PC share one save folder, so saves the host makes while a local client is joined are set aside too.
7. **Reporting a problem.** Right-click `ue4ss\Mods\GSSCoop\collect-logs.ps1` and choose *Run with PowerShell*. It zips the UE4SS, GSSCoop and game logs (and the newest crash report) into `gsscoop-logs-<date>.zip` on your Desktop.

**Uninstall:** delete `ue4ss\Mods\GSSCoop\` and its `mods.txt` line. To remove UE4SS too, delete `dwmapi.dll` and `ue4ss\`, or run Steam's *Verify integrity of game files*.

## Repo layout

| Path | What it is |
|---|---|
| `mod/GSSCoop/` | The UE4SS **C++** mod. Its layers are `src/core` (pure), `net` (ENet and Steam), `platform` (config, saves, Steamworks), and `game` (UE4SS). |
| `mod/common/` | Code shared by the C++ mods: clock, window focus, INI helpers. |
| `mod/GSSTracer/` | A research **C++** mod that logs which game functions run when you do something. |
| `mod/tests/` | Off-game unit tests for every mod's pure code. |
| `mod/CoopProbe/` | The UE4SS **Lua** research mod used for the feasibility spike and the dumps (see `docs/findings.md`). |
| `external/` | Pinned submodules: RE-UE4SS v4.0.0 and ENet v1.3.18. Never edit these. |
| `scripts/` | `build`, `deploy`, `package`, `launch-two`, `smoke-test`, `check-size`, `net-override`, `collect-logs`, `dump-game`, `new-system` |
| `docs/` | Architecture, conventions, protocol, findings, ADRs |

## Developer setup

1. **Install the tools:**
   - Visual Studio 2026 (Desktop C++), which includes CMake.
   - The Rust toolchain (`rustup`). UE4SS's patternsleuth needs it.
2. **GitHub access:** link your GitHub account to an Epic Games account, then **accept** the EpicGames org invite. Without that you can't fetch the `UEPseudo` submodule.
3. **Fetch the submodules.** The UE4SS submodules use SSH URLs; this rewrites them to HTTPS:
   ```powershell
   git submodule update --init
   git -C external/RE-UE4SS -c url."https://github.com/".insteadOf="git@github.com:" submodule update --init --recursive
   ```
4. **Build and test:**
   ```powershell
   .\scripts\build.ps1 -Tests          # off-game unit tests (fast, no UE4SS)
   .\scripts\build.ps1                 # GSSCoop.dll (first build compiles UE4SS, takes a while)
   .\scripts\deploy.ps1 -Mod GSSCoop
   .\scripts\launch-two.ps1            # two windows: left = host, right = client (-Auto: they host and join by themselves)
   .\scripts\smoke-test.ps1            # two instances connect by themselves, then both logs are checked (PASS/FAIL)
   .\scripts\check-size.ps1            # after large changes (see CONVENTIONS.md)
   .\scripts\package.ps1               # Desktop\GSSCoop.zip: a Win64 folder with UE4SS, steam_api64.dll and this build, to extract into GSS2\Binaries
   ```

### Research tools

- **UE4SS dumps:** `.\scripts\dump-game.ps1` starts the game. You load a save, and CoopProbe runs every dumper (objects, CXX headers, USMAP, Lua types, actors). The script then copies the results into `research\dumps\build-<steam build>\`, which is git-ignored because it's game IP.
  - Dumpers only see loaded classes, so always dump with a save loaded.
  - In game, **F11** re-runs the dump. Collect afterwards with `-CollectOnly`.
- **FModel** (`tools\FModel\FModel.exe`, git-ignored; download it from [fmodel.app](https://fmodel.app)) browses the pak.
  - In *Settings → Directory selector*, add the game folder `...\Gas Station Simulator`, set UE version **GAME_UE4_27**, and leave the AES key empty.
  - Optionally set *Settings → Mapping file* to the dumped `Mappings.usmap`.
- **GSSTracer** (`.\scripts\build.ps1 -Target GSSTracer`, then `.\scripts\deploy.ps1 -Mod GSSTracer`) answers "which game functions run when I do X?":
  1. Load a save and stand still. Press **F3** to record a 5 s baseline, which mutes the idle noise.
  2. Press **F2**, do the action (sell an item, pump fuel, ...), then press **F2** again.
  3. Read `ue4ss\Mods\GSSTracer\traces\trace-<time>.log`. It has an indented call tree and a summary of every function that fired.
  4. **F4** clears the mutes. Filters live in `Mods\GSSTracer\config\GSSTracer.ini`.
  5. To see argument values, add the function to `[Params] Functions`. Functions in `[Baseline] Keep` survive F3. Delete an old INI to get the new sections with comments.
- **CoopProbe keys:**
  - Ctrl+F2: log the pawn and net state.
  - Ctrl+F3: spawn a test cube.
  - Ctrl+F4 / Ctrl+F6 / Ctrl+F8: live reads (snapshot, watch changes, time test).
  - Shift+F2: log every customer's active task and its patience timers every 2 s.
  - Shift+F4: log each customer's in-car state (hidden, attachment, anim flags, montage) whenever it changes.
  - Shift+F6: dump every bool and number of each seated customer's body animation instance, to diff host and client.
  - Ctrl+F11: arm listen-hosting on the next save load.
  - Shift+F11: join.
  - F11: run every UE4SS dumper.
  - UI spike (off by default; set `UI_SPIKE = true` in `main.lua` or start the game with `COOPPROBE_UISPIKE=1`): logs the pause calls and pause state, dumps the main menu widgets and save slots, and draws test text on the HUD. Shift+F3 adds two test buttons to the main menu, Shift+F8 dumps the menu again.

  Each instance logs to `Mods\CoopProbe\probe-<role>.log`.
