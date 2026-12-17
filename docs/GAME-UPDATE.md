# Game update procedure

What to do when Steam updates Gas Station Simulator. Follow the steps in order. The goal is to find out whether the mod still works on the new build, fix what broke, and record the result in the README.

Steam doesn't keep the old build for us, and players can't easily stay on it, so start as soon as the build ID changes.

## What depends on the game build

| What | Where | Checked by |
|---|---|---|
| Class, function and property names (`/Script/...` and `/Game/...` paths, hooks) | `mod/GSSCoop/src`, `docs/systems/*.md` | `check-hooks.ps1` against a dump, and the `[hooks]` log lines at run time |
| Property sizes, array strides and struct field offsets | each system's `LayoutTable` (`game/engine/Prop.h`) | the layout checks when a session starts |
| One exe function: `AWashableCarMesh::ApplyBrushWashes` | the byte pattern `k_pattern` in `game/maintenance/BrushWashHook.cpp` | `check-exe.ps1` without the game, and the `[carwash]` log line at start |
| The build the mod was tested on | `k_tested_game_build` in `core/GameBuild.h` and the README's compatibility table | `check-repo.ps1`, and a `[steam]` warning at run time |
| Exe addresses and "read from the exe" notes | `docs/systems/shop.md`, `garage.md`, `quests.md`, `vehicles.md`, `maintenance.md` | nothing; they are per build |
| Steamworks SDK v155 | `platform/steam/SteamTypes.h`, the `Steamv155` path in `scripts/package.ps1` | the `[steam]` log line, `package.ps1` |
| UE4SS v4.0.0 | `external/RE-UE4SS` (pinned) | UE4SS starting at all; see [UE4SS-UPGRADE.md](UE4SS-UPGRADE.md) |

The mod reads the build from Steam. On a build other than `k_tested_game_build` it logs one warning and shows it on the Co-op tab, then runs as usual. The handshake refuses a client whose build differs from the host's.

## 1. Notice the update

1. Read the build ID Steam installed:
   ```powershell
   Select-String '"buildid"' 'D:\SteamLibrary\steamapps\appmanifest_1149620.acf'
   ```
   Compare it with the "Game build (Steam)" column of the README's [Compatibility](../README.md#compatibility) table. `check-repo.ps1` does the same and prints a `WARN` when the installed build isn't in the table's first row:
   ```
   WARN  Steam installed game build <new id>, but the README compatibility table's first row says 22000268 (docs/GAME-UPDATE.md)
   ```
   Right away, without starting the game, check the exe function the mod finds by its bytes:
   ```powershell
   .\scripts\check-exe.ps1
   ```
   `OK    AWashableCarMesh::ApplyBrushWashes  matches once, at base + 0x...` means the car wash hook still finds it. A `FAIL` means step 8.3.
2. The mod logs the build once Steam is up, in `ue4ss\Mods\GSSCoop\logs\gsscoop-<role>-<start time>.log`. The first line ends with "the game build follows once Steam is up", and then:
   ```
   12:00:01.234 [steam] Steam ready as <name> (<steam id>); game build 22000268, 0 DLC(s)
   ```
   On any build other than the tested one, the next line is:
   ```
   12:00:01.235 warning [steam] game build <new id> isn't the one GSSCoop <version> was tested on (22000268); some features may be off
   ```
   The **Co-op** tab (Ctrl+O) shows the same as "mod ..., protocol ..., game build ...", with the warning under it in orange, and **Shift+F6** writes `state dump: mod ..., protocol ..., game build ..., map '...'`.
3. What players see when their builds differ: the host turns the client away and logs `warning [session] refused <name>: different game version (their game build A, ours B)`. With `LoadHostStation` on, the client gets the toast "Could not join: different game version (game build A != host game build B; update the game on both PCs)" and the log line `error [world] could not load the host's world: different game version (...)`. A join that doesn't download the host's save logs `error [session] host refused: different game version (...)` instead.
4. The builds are only compared when both are known. A game where Steam never came up reports build 0 and isn't refused.
5. Two players on the same new build connect normally. The warning in step 1.2 is all they see, which is why the rest of this list matters.

## 2. Keep the old dumps

1. Work in the main checkout. `research/` is git-ignored, so worktrees don't have it.
2. Leave `research/dumps/build-<old id>/` and `build-<old id>-full/` where they are. New dumps go into a new folder, and the old ones are the only record of the old build.
3. Keep `research/traces/` and `research/probe/` as they are. They are the old build's reference logs.
4. The dumpers write over their files in the game folder (`Win64\UE4SS_ObjectDump.txt`, `CXXHeaderDump\`, ...). Until you have dumped on the new build, `dump-game.ps1 -CollectOnly` would copy the old build's files into the new build's folder. Don't use it yet.

## 3. Make new dumps

1. Close the game and run:
   ```powershell
   .\scripts\dump-game.ps1
   ```
   Load a save when the game is up. When it ends, it prints `Dump finished: <time> object dump=ok, CXX headers=ok, UHT headers=ok, USMAP=ok, Lua types=ok, actor dump=ok` and the files it collected. Every step should say `ok`.
2. Build GSSTracer (`deploy.ps1` copies the built DLL) and make the full dump:
   ```powershell
   .\scripts\build.ps1 -Target GSSTracer
   .\scripts\dump-game.ps1 -Full
   ```
   This loads every asset (slow, several GB of RAM) and adds `UHTHeaderDump\` and the Blueprint call lists in `bytecode\`.
3. Check the folder names: `research\dumps\build-<new id>\` and `build-<new id>-full\`. A folder named `build-unknown` means the script didn't find `appmanifest_1149620.acf`; pass `-GameDir`.
4. Check the engine version in the `.usmap` file name. For build 22000268 it is `GSS2-4.27.2-0+++UE4+Release-4.27-30afe5ff.usmap`; the last part is the UE4SS commit, not the game's. If the engine part changed, the update is bigger than usual: check UE4SS (step 8) before anything else.
5. See what changed in the classes and structs the mod uses:
   ```powershell
   .\scripts\diff-dumps.ps1
   ```
   It compares the two newest builds under `research\dumps` (each through its `-full` dump when there is one; `-Old` and `-New` take a build ID or a dump folder). The names come from the mod source: the class of every `/Script/...` and `/Game/...` path (hooks, `LayoutTable` groups, lookups) and every struct named in a layout comment such as `FWallMaterialStruct (GSS2.hpp)` in `Walls.cpp`. Each changed one is listed with its old (`-`) and new (`+`) lines:
   ```
   CHANGED  FWallMaterialStruct  (used at Walls.cpp:25)
       - float CurrentDurability; // 0x0008 (size: 0x4)
       + float CurrentDurability; // 0x000C (size: 0x4)
   GONE     NozzleData  (used at CarWashParts.cpp:54)
   ```
   `MISSING` lines are Blueprint classes the new dump didn't load, which proves nothing. It exits 1 when something changed or is gone. To see a whole file's changes, `git diff --no-index` the two `CXXHeaderDump` folders.

## 4. Run check-hooks against the new dumps

1. From the main checkout:
   ```powershell
   .\scripts\check-hooks.ps1
   ```
   With no `-Dump` it reads every dump of the newest build (the highest build ID), `-full` and plain alike. To check one dump, name it:
   ```powershell
   .\scripts\check-hooks.ps1 -Dump research\dumps\build-<new id>\UE4SS_ObjectDump.txt
   ```
2. Check the summary at the end names the new build:
   ```
   dumps: research\dumps\build-<new id>-full\UE4SS_ObjectDump.txt, research\dumps\build-<new id>\UE4SS_ObjectDump.txt, plus <n> paths from traces (<t> s)
   checked <n> code paths (<n> missing) and <n> doc refs (<n> missing) in <t> s
   ```
3. Each `FAIL` line is a path in the mod's code that the new build doesn't have:
   ```
   FAIL  mod/GSSCoop/src/<file>:<line>  /Script/GSS2.<Class>:<Function>  (not in dump; did you mean <Class>:<Function>)
   ```
   Any FAIL means the mod is broken on this build. The script exits 1.
4. `WARN` lines are doc references. Some were already missing on the old build (hypotheses, assets the dump didn't load). To find the new ones, run it once against the old dump with `-Dump` and compare the two lists. `-Quiet` prints failures only, and `-Strict` makes doc misses fail too.
5. The script also counts function paths from the GSSTracer logs in `research/traces/`. Those logs come from the old build, so a code path that is only found there isn't proof it still exists. Run it once more with `-NoTraces`: a path that fails only then is one to check in the new dump or trace again.

## 5. Probe checks

CoopProbe is the Lua research mod. `dump-game.ps1` deploys it, and it logs to `ue4ss\Mods\CoopProbe\probe-solo.log` (`probe-<role>.log` under `launch-two.ps1`).

1. Load a save and press **Ctrl+F4**. The snapshot logs the warehouse racks and their `Inventory`, the wallet (`GetMoney` against the inventory's money), the trash bins, the shelf count and the clock, and writes `names-solo.txt`.
2. Compare it with the baseline of the last checked build, the newest `research\probe\*reads_probe-*.log` unless you name one:
   ```powershell
   .\scripts\compare-probe.ps1
   .\scripts\compare-probe.ps1 -Baseline research\probe\2026-12-01_reads_probe-host.log -BaselineNames research\probe\2026-12-01_reads_names-host.txt -CurrentNames <Win64>\ue4ss\Mods\CoopProbe\names-solo.txt
   ```
   It fails when a read of the baseline is missing, or reads less than before (`<none>`, `nil`, `?`). Money and capacities are expected to differ and aren't compared. Load the same save as the baseline, or the racks and bins may differ for that reason alone. With the names files, actor classes that are gone are listed as `WARN`.
3. **Ctrl+F2** logs the pawn and net state, and **Ctrl+F12** logs each fuel price board's checks. Use them if the snapshot looks wrong.
4. Once the build checks out, save the new logs in `research/probe/` with the date in the name. They are the next build's baseline.

## 6. Smoke test

1. Build and deploy the current `main`:
   ```powershell
   .\scripts\build.ps1 -Tests
   .\scripts\build.ps1
   .\scripts\deploy.ps1 -Mod GSSCoop
   ```
2. Run the scripted two-instance test. It needs Steam running, a save to continue and `Method` set to `Auto` or `Direct`:
   ```powershell
   .\scripts\smoke-test.ps1 -KeepOpen
   ```
   It passes with `PASS: the client joined and the host sees its player`.
3. It fails on `error [session]`, `error [world]` and `error [net]` lines, and on the game build checks of step 7 in either log (`FAIL` lines after `Logs:`). It also prints the first 10 errors of each log.
4. With `-KeepOpen`, press **Shift+F6** in both games so the hook table ends up in the logs (step 7), then close them.

## 7. Read the logs

The layout checks run when a session starts (hosting or joining), so read the logs from the smoke test: `ue4ss\Mods\GSSCoop\logs\gsscoop-host-*.log` and `gsscoop-client-*.log`. `check-log.ps1` runs the smoke test's checks on any saved log:

```powershell
.\scripts\check-log.ps1 (Get-ChildItem '<Win64>\ue4ss\Mods\GSSCoop\logs\gsscoop-*.log')
```

It fails on layout errors and `[layout]` warnings, `[hooks]` errors, native (`/Script/`) hooks that never resolved, Shift+F6 `hook pending` lines for native hooks after a save loaded, `[carwash]` warnings and `[steam]` warnings (a "Steam not ready yet" only when Steam never came up). Blueprint hooks still pending after the save loaded are `WARN`: many Blueprints only load when the game needs them (Dennis, the loan biker, phone calls), so compare that list with a log from the old build. The table says what each line means:

| Line | Meaning |
|---|---|
| `error [<system>] <feature> is off, the game's layout changed: <problems>` | A `LayoutTable` doesn't match. That feature is off for the session. |
| problems: `<Class> has no <Prop>`, `<Class>.<Prop> is <n> bytes, expected <m>`, `<Class>.<Prop> entries are 0x<n> bytes, expected 0x<m>`, `<Struct>.<Field> is at 0x<a> with <n> bytes, expected 0x<b> with <m>`, `<Class>.<Prop> is not an array`, `class /Script/GSS2.<Class> is gone` | What changed, one per property. |
| `warning [layout] <problem>; reads of it are skipped` | A property read outside the tables doesn't match. The reads return nothing. |
| `[hooks] <system>: '<path>' not found yet; retrying every 2 s ...` | Normal in the menu for Blueprint functions. Still there after a save has loaded means the function is gone. A native (`/Script/`) function is a `warning`: those are always loaded. |
| `hooks: N active, M pending, K unsupported`, then `hook pending [<system>] <path>` (Shift+F6) | Any `pending` with a save loaded is a hook that no longer resolves. |
| `error [hooks] <system>: '<path>' has no parameter '<name>'` or `parameter '<name>' is N bytes, read as M` | A hooked function's parameters changed. |
| `[carwash] found ApplyBrushWashes by its bytes at base + 0x<rva>; watching it` | The car wash hook is in. |
| `warning [carwash] ApplyBrushWashes wasn't found in this game build; another player's spray won't show` | The byte pattern in `BrushWashHook.cpp` matches no place. `check-exe.ps1` says the same without the game. |
| `warning [carwash] ApplyBrushWashes matched more than one place in this game build; ...` | The pattern is too loose for this build, so the hook stays off rather than guess. |
| `warning [steam] Steam not ready yet (steam_api64.dll has no <export>); ...` | The game shipped a different Steamworks SDK. |
| `warning [steam] game build <id> isn't the one GSSCoop <version> was tested on (<tested id>); ...` | Expected on a new build until step 9. |

If there is no GSSCoop log at all, UE4SS itself didn't start the mod. Read `Win64\ue4ss\UE4SS.log` (step 8).

Then a short manual pass in two games, aimed at what the checks can't see: check out a customer at a register, fill a car at a pump, restock a shelf, spray a car at the car wash, paint a wall, and open the PC's worker tabs. The README's [What syncs](../README.md#what-syncs) lists what each should do.

## 8. Fix what broke

1. **Renamed paths** (check-hooks FAIL, pending hooks): fix the path in the code, then run `check-hooks.ps1` again.
2. **Layouts:** take the new offsets, sizes and strides from the new `CXXHeaderDump` and update the `LayoutTable` and its constants (`k_*_offset` and the entry sizes next to it).
3. **The exe function:** the mod finds `AWashableCarMesh::ApplyBrushWashes` by the byte pattern `k_pattern` in `BrushWashHook.cpp`, the function's first 82 bytes with the stack size, RIP-relative offsets, stack slots and the member offset left as `??`. When `check-exe.ps1` fails:
   - Find the function in the new `GSS2-Win64-Shipping.exe` with a disassembler (x64dbg, Ghidra, or Python with `pefile` and `capstone`). It is the native body that `ACarWashPistol::WashLineTrace` calls with the hit UVs, and it still starts much like the old pattern: four pushes, a stack frame, the stack cookie, then a critical section made with spin count 4000 (`BA A0 0F 00 00`).
   - Copy its first 60 to 100 bytes into `k_pattern`, with `??` for every RIP-relative displacement, stack offset and member offset, and keep the opcodes and constants.
   - Run `check-exe.ps1` until it says `matches once` at the address you found, then update the build and address in the comment above `k_pattern`.
4. **Exe addresses in the docs:** the `0x14...` addresses in `docs/systems/shop.md`, `garage.md`, `quests.md` and `vehicles.md`, and the notes marked "read from the exe (build 22000268)" in `maintenance.md` and `garage.md`, belong to the old build. Don't use them on the new one. Find them again before relying on one, and change the build number next to it when you do.
5. **Steamworks:** if `Engine\Binaries\ThirdParty\Steamworks\Steamv155\` is gone or `package.ps1` can't find `steam_api64.dll`, follow `docs/adr/0003-steam-transport.md`: check the exports and the size checks in `SteamTypes.h`, and the path in `package.ps1`.
6. **UE4SS:** if UE4SS no longer starts or finds the engine, a newer UE4SS release may be needed. Follow [UE4SS-UPGRADE.md](UE4SS-UPGRADE.md): the submodule, your install and every player's install move together.
7. After the fixes, build, run the unit tests, deploy, and repeat steps 4 to 7.

## 9. Record it

1. **Compatibility table** (README): set the "Game build (Steam)" cell of the `main (unreleased)` row to the new ID. If a release works on the new build without changes, add the new ID to its row (`22000268, <new id>`). Older rows stay as they are. `check-repo.ps1` fails when `k_tested_game_build` isn't in the first row, and warns when the installed build isn't.
2. **Version constants** (`mod/GSSCoop/src/core/Version.h`):
   - `k_protocol_version`: bump it only if a fix changed the wire format. Then update `docs/protocol.md`, the README's "Current as of protocol" line and the compatibility row too.
   - `k_mod_version`: bump it for the release that supports the new build, with its `CHANGELOG.md` section.
3. **CHANGELOG.md** (Unreleased): say which game build the fixes are for, and list them.
4. **docs/findings.md:** the "Install facts" and "Dump index" headings name the build. Update them once the facts are checked again (UE version, Steamworks version, pak not encrypted).
5. **The tested build:** set `k_tested_game_build` in `mod/GSSCoop/src/core/GameBuild.h` to the new ID, so players on it no longer see the warning. If `k_pattern` changed, its comment names the build it was read from.
6. Run `.\scripts\check-repo.ps1` and `.\scripts\check-size.ps1`.

## When to tell players to wait

Tell players not to update, or not to play co-op on the new build, when any of these hold:

- `check-hooks.ps1` has a FAIL.
- A layout error names a feature, or a hook stays pending after a save loads (`check-log.ps1`).
- The smoke test fails, or the game crashes with the mod.
- `check-exe.ps1` fails. Only the car wash spray is affected, so this one alone can wait for a fix if players are told.
- The manual pass breaks a synced system.

Say so where players look: a pinned GitHub issue, and a line above the README's Compatibility table ("Game build <id> is not supported yet"). Remove both once a release supports the build.

If everything passes without code changes, the current release works on the new build: update the compatibility table (step 9) and say so in the release notes.
