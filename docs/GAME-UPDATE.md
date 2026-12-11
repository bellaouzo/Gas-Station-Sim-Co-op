# Game update procedure

What to do when Steam updates Gas Station Simulator. Follow the steps in order. The goal is to find out whether the mod still works on the new build, fix what broke, and record the result in the README.

Steam doesn't keep the old build for us, and players can't easily stay on it, so start as soon as the build ID changes.

## What depends on the game build

| What | Where | Checked by |
|---|---|---|
| Class, function and property names (`/Script/...` and `/Game/...` paths, hooks) | `mod/GSSCoop/src`, `docs/systems/*.md` | `check-hooks.ps1` against a dump, and the `[hooks]` log lines at run time |
| Property sizes, array strides and struct field offsets | each system's `LayoutTable` (`game/engine/Prop.h`) | the layout checks when a session starts |
| One exe address: `AWashableCarMesh::ApplyBrushWashes` | `k_rva` and `k_prologue` in `game/maintenance/BrushWashHook.cpp` | a 16-byte prologue compare at start |
| Exe addresses and "read from the exe" notes | `docs/systems/shop.md`, `garage.md`, `quests.md`, `vehicles.md`, `maintenance.md` | nothing; they are per build |
| Steamworks SDK v155 | `platform/steam/SteamTypes.h`, the `Steamv155` path in `scripts/package.ps1` | the `[steam]` log line, `package.ps1` |
| UE4SS v4.0.0 | `external/RE-UE4SS` (pinned) | UE4SS starting at all |

The mod has no list of supported game builds. It reads the build from Steam and only compares host and client builds in the handshake.

## 1. Notice the update

1. Read the build ID Steam installed:
   ```powershell
   Select-String '"buildid"' 'D:\SteamLibrary\steamapps\appmanifest_1149620.acf'
   ```
   Compare it with the "Game build (Steam)" column of the README's [Compatibility](../README.md#compatibility) table.
2. The mod logs the build once Steam is up, in `ue4ss\Mods\GSSCoop\logs\gsscoop-<role>-<start time>.log`. The first line ends with "the game build follows once Steam is up", and then:
   ```
   12:00:01.234 [steam] Steam ready as <name> (<steam id>); game build 22000268, 0 DLC(s)
   ```
   The **Co-op** tab (Ctrl+O) shows the same as "mod ..., protocol ..., game build ...", and **Shift+F6** writes `state dump: mod ..., protocol ..., game build ..., map '...'`.
3. What players see when their builds differ: the host turns the client away (the host's log has no line for it). With `LoadHostStation` on, the client gets the toast "Could not join: different game version (game build A != host game build B; update the game on both PCs)" and the log line `error [world] could not load the host's world: different game version (...)`. A join that doesn't download the host's save logs `error [session] host refused: different game version (...)` instead.
4. The builds are only compared when both are known. A game where Steam never came up reports build 0 and isn't refused.
5. Two players on the same new build connect normally. Nothing warns them that the mod hasn't been checked on it, which is why the rest of this list matters.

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
4. Check the engine version in the `.usmap` file name. For build 22000268 it is `GSS2-4.27.2-0+++UE4+Release-4.27-30afe5ff.usmap`. If the engine part changed, the update is bigger than usual: check UE4SS (step 8) before anything else.
5. See what changed in the native headers. There's no script for this; diff the folders by hand:
   ```powershell
   git diff --no-index --stat research\dumps\build-<old id>-full\CXXHeaderDump research\dumps\build-<new id>-full\CXXHeaderDump
   git diff --no-index research\dumps\build-<old id>-full\CXXHeaderDump\GSS2.hpp research\dumps\build-<new id>-full\CXXHeaderDump\GSS2.hpp
   ```
   Note the classes and structs the mod uses that changed. The `LayoutTable` comments name the header each layout came from (for example `FWallMaterialStruct (GSS2.hpp)` in `Walls.cpp`).

## 4. Run check-hooks against the new dumps

1. From the main checkout:
   ```powershell
   .\scripts\check-hooks.ps1
   ```
   With no `-Dump` it reads the newest `-full` dump, plus the other dumps of the same build. A `-full` dump of the old build wins over a plain dump of the new one, so make the `-Full` dump first, or name the dump:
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
5. The script also counts function paths from the GSSTracer logs in `research/traces/`. Those logs come from the old build, so a code path that is only found there isn't proof it still exists. Check it in the new dump or trace it again.

## 5. Probe checks

CoopProbe is the Lua research mod. `dump-game.ps1` deploys it, and it logs to `ue4ss\Mods\CoopProbe\probe-solo.log` (`probe-<role>.log` under `launch-two.ps1`). These are reads to look over, not pass/fail checks.

1. Load a save and press **Ctrl+F4**. The snapshot logs the warehouse racks and their `Inventory`, the wallet (`GetMoney` against the inventory's money), the trash bins, the shelf count and the clock, and writes `names-solo.txt`.
2. Compare it with the old build's reads in `research/probe/` (`2026-12-01_reads_probe-host.log`, `2026-12-01_reads_names-host.txt`). Every line should still find its objects and read numbers, not `<none>` or `nil`.
3. **Ctrl+F2** logs the pawn and net state, and **Ctrl+F12** logs each fuel price board's checks. Use them if the snapshot looks wrong.
4. Save the new logs in `research/probe/` with the date in the name.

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
3. It only fails on `error [session]`, `error [world]` and `error [net]` lines. It also prints the first 10 errors of each log, and layout errors are among them, so read that list even on a PASS.
4. With `-KeepOpen`, press **Shift+F6** in both games so the hook table ends up in the logs (step 7), then close them.

## 7. Read the logs

The layout checks run when a session starts (hosting or joining), so read the logs from the smoke test: `ue4ss\Mods\GSSCoop\logs\gsscoop-host-*.log` and `gsscoop-client-*.log`. A quick filter:

```powershell
Select-String -Path '<Win64>\ue4ss\Mods\GSSCoop\logs\gsscoop-*.log' -Pattern ' error \[', ' warning \[(layout|hooks|carwash|steam)\]'
```

| Line | Meaning |
|---|---|
| `error [<system>] <feature> is off, the game's layout changed: <problems>` | A `LayoutTable` doesn't match. That feature is off for the session. |
| problems: `<Class> has no <Prop>`, `<Class>.<Prop> is <n> bytes, expected <m>`, `<Class>.<Prop> entries are 0x<n> bytes, expected 0x<m>`, `<Struct>.<Field> is at 0x<a> with <n> bytes, expected 0x<b> with <m>`, `<Class>.<Prop> is not an array`, `class /Script/GSS2.<Class> is gone` | What changed, one per property. |
| `warning [layout] <problem>; reads of it are skipped` | A property read outside the tables doesn't match. The reads return nothing. |
| `warning [hooks] <system>: '<path>' not found yet; retrying every 2 s ...` | Normal in the menu for Blueprint functions. Still there after a save has loaded means the function is gone. |
| `hooks: N active, M pending, K unsupported`, then `hook pending [<system>] <path>` (Shift+F6) | Any `pending` with a save loaded is a hook that no longer resolves. |
| `error [hooks] <system>: '<path>' has no parameter '<name>'` or `parameter '<name>' is N bytes, read as M` | A hooked function's parameters changed. |
| `warning [carwash] ApplyBrushWashes isn't where build 22000268 has it; another player's spray won't show` | The exe address in `BrushWashHook.cpp` is stale. Expected on every new build. |
| `warning [steam] Steam not ready yet (steam_api64.dll has no <export>); ...` | The game shipped a different Steamworks SDK. |

If there is no GSSCoop log at all, UE4SS itself didn't start the mod. Read `Win64\ue4ss\UE4SS.log` (step 8).

Then a short manual pass in two games, aimed at what the checks can't see: check out a customer at a register, fill a car at a pump, restock a shelf, spray a car at the car wash, paint a wall, and open the PC's worker tabs. The README's [What syncs](../README.md#what-syncs) lists what each should do.

## 8. Fix what broke

1. **Renamed paths** (check-hooks FAIL, pending hooks): fix the path in the code, then run `check-hooks.ps1` again.
2. **Layouts:** take the new offsets, sizes and strides from the new `CXXHeaderDump` and update the `LayoutTable` and its constants (`k_*_offset` and the entry sizes next to it).
3. **The exe address:** find `AWashableCarMesh::ApplyBrushWashes` in the new `GSS2-Win64-Shipping.exe` with a disassembler. There's no tool for this in the repo. Update `k_rva` (the address minus the module base), `k_prologue` (its first 16 bytes), and the build number in the comment and the log line.
4. **Exe addresses in the docs:** the `0x14...` addresses in `docs/systems/shop.md`, `garage.md`, `quests.md` and `vehicles.md`, and the notes marked "read from the exe (build 22000268)" in `maintenance.md` and `garage.md`, belong to the old build. Don't use them on the new one. Find them again before relying on one, and change the build number next to it when you do.
5. **Steamworks:** if `Engine\Binaries\ThirdParty\Steamworks\Steamv155\` is gone or `package.ps1` can't find `steam_api64.dll`, follow `docs/adr/0003-steam-transport.md`: check the exports and the size checks in `SteamTypes.h`, and the path in `package.ps1`.
6. **UE4SS:** if UE4SS no longer starts or finds the engine, a newer UE4SS release may be needed. Bump `external/RE-UE4SS` to the tag matching the new `UE4SS.dll` in its own commit, and update the UE4SS column and badge in the README (CONVENTIONS §6).
7. After the fixes, build, run the unit tests, deploy, and repeat steps 4 to 7.

## 9. Record it

1. **Compatibility table** (README): set the "Game build (Steam)" cell of the `main (unreleased)` row to the new ID. If a release works on the new build without changes, add the new ID to its row (`22000268, <new id>`). Older rows stay as they are. `check-repo.ps1` doesn't check this column.
2. **Version constants** (`mod/GSSCoop/src/core/Version.h`):
   - `k_protocol_version`: bump it only if a fix changed the wire format. Then update `docs/protocol.md`, the README's "Current as of protocol" line and the compatibility row too.
   - `k_mod_version`: bump it for the release that supports the new build, with its `CHANGELOG.md` section.
3. **CHANGELOG.md** (Unreleased): say which game build the fixes are for, and list them.
4. **docs/findings.md:** the "Install facts" and "Dump index" headings name the build. Update them once the facts are checked again (UE version, Steamworks version, pak not encrypted).
5. **The build number in code:** the comment and log line in `BrushWashHook.cpp`.
6. Run `.\scripts\check-repo.ps1` and `.\scripts\check-size.ps1`.

## When to tell players to wait

Tell players not to update, or not to play co-op on the new build, when any of these hold:

- `check-hooks.ps1` has a FAIL.
- A layout error names a feature, or a hook stays pending after a save loads.
- The smoke test fails, or the game crashes with the mod.
- The manual pass breaks a synced system.

Say so where players look: a pinned GitHub issue, and a line above the README's Compatibility table ("Game build <id> is not supported yet"). Remove both once a release supports the build.

If everything passes without code changes, the current release works on the new build: update the compatibility table (step 9) and say so in the release notes.
