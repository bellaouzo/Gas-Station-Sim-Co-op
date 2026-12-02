# Gas Station Simulator Co-op

A co-op mod for **Gas Station Simulator** (Steam app 1149620, Unreal Engine 4.27), built on [RE-UE4SS](https://github.com/UE4SS-RE/RE-UE4SS).

**Status:** milestone 1 is in progress. Two players can run one station together, but customers aren't shared yet (see [What syncs](#what-syncs)). See `docs/ARCHITECTURE.md` for how it works and `docs/CONVENTIONS.md` for how the repo is organized.

## What syncs

Current as of protocol 18. Every feature can be turned off under `[Features]` in `GSSCoop.ini`.

| What | How it works | Flag |
|---|---|---|
| Player positions | Remote players show up as customer characters that walk where they walk. Each player gets a fixed look by player id. | `SyncPlayers` |
| Money | One wallet for the session, owned by the host. Sales and purchases on any machine show for everyone. | `ShareMoney` |
| Time of day | The host's clock, day and sun. Clients snap to it when 2 or more game minutes off. | `SyncTime` |
| Shelves | Restocking, placing items by hand and sales change the same shelves for everyone. | `ShareShelves` |
| Warehouse | Unloading a delivery or taking stock out changes one shared warehouse. | `ShareWarehouse` |
| Registers and pumps | One player at a time per register and per pump. | `LockStations` |

**Not synced yet:**
- **Customers.** Each game spawns its own, so each player serves different customers. With `SuppressClientLogic=1` a client shows the host's customers and cars instead, moving and animating like the host's. Clients also know what each one is doing (shopping, queueing at the register, fueling) and in what order they reached each station. A client can check out the host's customers at its register (`ServeHostCustomers`, on by default); the host pays and the customer reacts and leaves on both screens. Fueling them from a client isn't possible yet.
- **Orders.** Each player orders from their own PC. The cost comes out of the shared wallet and the goods land in the shared warehouse, but only the player who ordered sees the delivery truck.
- **Items in hand, thrown items and trash.**
- **Fuel tank levels and fuel prices.**
- **Employees, popularity, upgrades and building.**
- **Pausing.** The host's ESC menu stops the host's clock, and clients get pulled back to it.
- **Saves.** The host's save doesn't record co-op state yet. Clients' own saves are protected (see Playing).

## Compatibility

| GSSCoop | Game build (Steam) | UE4SS | Protocol |
|---|---|---|---|
| 0.1.0 (unreleased) | 22000268 | v4.0.0 (`30afe5ff`) | 18 |

Both players need the **same GSSCoop version**; the host rejects a different protocol.

## Playing (milestone 1)

1. **Install UE4SS v4.0.0.** Download the `UE4SS_v4.0.0.zip` release and extract it into `...\Gas Station Simulator\GSS2\Binaries\Win64\`, next to `GSS2-Win64-Shipping.exe`.
2. **Install GSSCoop:**
   - Copy `main.dll` into `Win64\ue4ss\Mods\GSSCoop\dlls\`.
   - Add the line `GSSCoop : 1` to `ue4ss\Mods\mods.txt`, above the `Keybinds` line.
   - Developers can do both with `.\scripts\deploy.ps1 -Mod GSSCoop` instead.
3. **Configure.** Start the game once to generate `ue4ss\Mods\GSSCoop\config\GSSCoop.ini`. Set your `Name`, and on the client set the host's `JoinAddress`.
4. **Load the map.** Both players load a save on the same map.
5. **Connect.** The host presses **F6**, and the client presses **F8**. Press the same key again to leave.
   - The host must allow UDP port 7777 through the firewall.
   - For internet play, the host must also forward UDP 7777 on their router.
   - If the host can't be reached, the client gives up after about 5 s and logs why (`ue4ss\UE4SS.log`).
   - If a game closes, the other side ends the session or removes that player right away. If a game crashes or the connection drops, that takes 5 to 10 s.
6. **Your own saves are safe as a client.** Joining backs up your saves, and they are put back when you leave and again before the next map loads.
   - Anything the game saves while you're joined, or after you leave but before you return to the menu or load a save, is moved to `%LOCALAPPDATA%\GSS2\Saved\GSSCoop\set-aside\` rather than deleted.
   - If the game closes mid-session, the backup is put back the next time you start it with GSSCoop installed.
   - Turn it off with `ProtectClientSaves=0` in `GSSCoop.ini`.
   - Two instances on one PC share one save folder, so saves the host makes while a local client is joined are set aside too.
7. **Reporting a problem.** Right-click `ue4ss\Mods\GSSCoop\collect-logs.ps1` and choose *Run with PowerShell*. It zips the UE4SS, GSSCoop and game logs (and the newest crash report) into `gsscoop-logs-<date>.zip` on your Desktop.

**Uninstall:** delete `ue4ss\Mods\GSSCoop\` and its `mods.txt` line. To remove UE4SS too, delete `dwmapi.dll` and `ue4ss\`, or run Steam's *Verify integrity of game files*.

## Repo layout

| Path | What it is |
|---|---|
| `mod/GSSCoop/` | The UE4SS **C++** mod. Its layers are `src/core` (pure), `net` (ENet), `platform`, and `game` (UE4SS). |
| `mod/common/` | Code shared by the C++ mods: clock, window focus, INI helpers. |
| `mod/GSSTracer/` | A research **C++** mod that logs which game functions run when you do something. |
| `mod/tests/` | Off-game unit tests for every mod's pure code. |
| `mod/CoopProbe/` | The UE4SS **Lua** research mod used for the feasibility spike and the dumps (see `docs/findings.md`). |
| `external/` | Pinned submodules: RE-UE4SS v4.0.0 and ENet v1.3.18. Never edit these. |
| `scripts/` | `build`, `deploy`, `launch-two`, `check-size`, `net-override`, `collect-logs` |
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
   .\scripts\launch-two.ps1            # two windows: left = host, right = client
   .\scripts\check-size.ps1            # after large changes (see CONVENTIONS.md)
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
