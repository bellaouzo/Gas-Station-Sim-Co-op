# Building and testing

How to build GSSCoop from source, run the tests and package a release. Players don't need any of this; the [README](../README.md#install) covers installing a release.

Testing a feature in game without playing up to it: the Host tools tab, [HOST-TOOLS.md](HOST-TOOLS.md).

## Requirements

- **Visual Studio 2026** with the *Desktop development with C++* workload. It includes CMake.
- **The Rust toolchain** (`rustup`). UE4SS's patternsleuth needs it.
- **A GitHub account linked to an Epic Games account**, with the EpicGames org invite **accepted**. Without that you can't fetch the `UEPseudo` submodule.

## Get the source

The UE4SS submodules use SSH URLs. The second command rewrites them to HTTPS:

```powershell
git submodule update --init
git -C external/RE-UE4SS -c url."https://github.com/".insteadOf="git@github.com:" submodule update --init --recursive
```

`external/` holds pinned submodules (RE-UE4SS v4.0.0 and ENet v1.3.18). Never edit them.

## Build

```powershell
.\scripts\build.ps1 -Tests          # off-game unit tests (fast, no UE4SS)
.\scripts\build.ps1                 # GSSCoop.dll (the first build compiles UE4SS and takes a while)
.\scripts\build.ps1 -Fast           # GSSCoopFast.dll: the same mod, unoptimized, in about half the time
```

`-Tests` builds only the unit tests. Run the plain build before deploying.

Builds take turns: a second `build.ps1` started while one is running (another terminal, an agent in a worktree) waits for it, because each build already uses every core.

### Fast builds

`-Fast` compiles the same sources without the optimizer into a second DLL, `GSSCoopFast.dll`, with its own object files. `deploy.ps1 -Mod GSSCoop -Fast` installs it.

| After changing | `build.ps1` | `build.ps1 -Fast` |
|---|---|---|
| one `.cpp` | 6 to 8 s | about the same |
| a message header | 25 to 40 s | 15 to 25 s |
| `MsgType.h`, or a full rebuild | about 70 s | about 35 s |

- **Use it** while a change takes several build-and-try rounds and touches headers many files include: a new message, a change to `core/`, a refactor.
- **Don't use it** for a one-file change (it saves nothing), for anything you measure (frame time, hitches, packet rates), or for a build someone else will run. The unoptimized mod does the same things, only slower.
- **Before handing a change over,** run the plain `build.ps1` and deploy without `-Fast`. `package.ps1` only ever takes `GSSCoop.dll`.
- The two DLLs don't share object files, so switching to the other one compiles whatever changed since it was last built.

### Keeping builds fast

What makes this build slow is the `Message` variant in `core/protocol/Protocol.h`, which holds every message, and the Unreal headers. The layout keeps both away from most files. `check-repo.ps1` fails on the first and the last of these rules; the others are up to you.

- **Include the message header you use, not `Protocol.h`.** `StockMessages.h` costs nothing; `Protocol.h` costs seconds per file and makes the file rebuild on every protocol change. No header may include it.
- **Send, queue and route without the variant.** `Session`, `Outbox` and `MessageRouter` take a `MessageRef`, which any message struct converts to. To keep messages for later, hold a `core::MessageList`, never a `std::vector<core::Message>`.
- **A new message** gets its struct in its system's `*Messages.h` with `k_type`, `k_dir` and `k_fields`, and one line in the variant in `Protocol.h`. Nothing else needs to list it.
- **Only a `.cpp` that reads a message of unknown type includes `Protocol.h`** (`decode`, `std::get_if` on a `Message`). Today that is the session, the codec and two game files.
- **Don't add to the precompiled header** (the list in `mod/GSSCoop/CMakeLists.txt`) anything that changes often: every edit to a header in it recompiles all 260 files. It holds the Unreal and standard headers plus `Session.h`.
- **Keep headers light.** Forward-declare classes and Unreal types in headers and include them in the `.cpp`. A header included by `CoopController.h` or `SyncSystems.h` reaches most of the game layer.
- **Give every `.cpp` a name of its own.** MSBuild compiles files that share a name one at a time after everything else, which added about 7 s to a full build.

To see where the time goes, set `$env:_CL_ = '/Bt+'` before `build.ps1`: the compiler then prints the front-end (`c1xx`) and optimizer (`c2`) time of every file. Things that were tried and did not help here: unity builds, Ninja, `UseMultiToolTask`, a bigger precompiled header and less inlining.

GitHub Actions runs the unit tests on every push and pull request (`.github/workflows/tests.yml`). It checks out only `external/enet`, since the mod build needs the private UEPseudo submodule.

## Run it in the game

```powershell
.\scripts\deploy.ps1 -Mod GSSCoop   # copies the build into ue4ss\Mods and adds its mods.txt line
.\scripts\deploy.ps1 -Mod GSSCoop -Fast   # the same for the unoptimized build
.\scripts\launch-two.ps1            # two windows: left is the host, right is the client
.\scripts\launch-two.ps1 -Auto      # the same, but they host and join by themselves
```

`deploy.ps1 -Mod GSSCoop` does the README's install steps for GSSCoop (the files and the `mods.txt` line) for you. It refuses while any game instance runs, since UE4SS holds the mod DLLs open and reads `mods.txt` only at start. `launch-two.ps1` needs Steam running.

Every script that needs the game folder takes it from `scripts/lib/GamePaths.ps1`: the script's `-GameDir` when given, else the `GSS_GAME_DIR` environment variable, else `D:\SteamLibrary\steamapps\common\Gas Station Simulator`. If your game is elsewhere, set `GSS_GAME_DIR` once instead of passing `-GameDir` to each script. `collect-logs.ps1` ships with the mod and finds the game from where it is installed.

### Performance in game

The mod runs on the game thread, so anything slow it does is a dropped frame. The log's `[perf]` lines show where the time goes:

- `N frame(s) spent 4 ms or more in the mod; the worst X ms, A in Part, B in Part, C in Part`: the mod's own tick (every sync system's update and tick, messages received, sending, and the hook callbacks of that frame), with the three parts of the worst frame that took the most. At most once per 30 s, and only when a frame was slow. After `hook callbacks` comes the hook that took the most of it, as `(Z ms in <system> <Class:Function>)`, and after `messages received` the message type that took a millisecond or more to handle, as `(Z ms in <Type>)`.
- `game: F fps average, the longest frame X ms, N of 50 ms or more; hook callbacks H ms a frame (the most in one frame M ms, Z of it in <system> <Class:Function>), C game calls checked a frame; most in <system> <Class:Function> ...`: every 30 s during a session. The fps is the whole game's, measured between the mod's ticks. Hook callbacks are the time spent in the mod's callbacks while the game runs its own code; the calls checked are the Blueprint functions and ProcessEvent calls the hooks looked at, hooked or not.
- `loading <path> held the game for N ms`: a blocking asset load on the game thread.
- `loaded <path> in the background in N ms`: a replica class or tool mesh that loaded without holding the game; N is how long the replica waited for it. `<path> still loading after 5 s; finishing it on the game thread` means the background load was too slow and a blocking one finished it. For tool copies it is `asking again and waiting` instead: they never load blocking and show late.
- `showing player N's <tool> took N ms (A of B copies new, C given an animation)` and `giving player N's <tool> its new animation took N ms`: a held-tool copy that took 5 ms or more. New copies are spawns that missed `ToolPartPool`.

Rules that keep it fast:

- **Look objects up through `game/engine/ObjectLookup.h`**, never `UObjectGlobals::StaticFindObject`, `FindAllOf` or `FindFirstOf` (`check-repo.ps1` fails on those). UE4SS's `StaticFindObject` walks every object in the game when the object isn't there, several milliseconds in a loaded map, and the hook registry used to retry every missing Blueprint hook that way every 2 s. `find_object` and `find_all_of` go through the engine's hash tables, so a miss costs a few lookups.
- **Don't load on the game thread.** `asset_ready` (`AssetLoads.h`) starts a background load through the engine's async Blueprint nodes (`KismetSystemLibrary:LoadAsset` and `LoadAssetClass`) and is true once the asset is in; spawn after that. `load_blocking` is the fallback and remembers a path that failed. Replicas spawn one a frame, and tool copies are kept hidden and not ticking for the next time (`ToolPartPool`), and only get a new animation when it changed.
- **Don't walk every class or object.** `find_all_of` finds the class through the engine's name hash, not by walking every `UClass`.
- **Text on the HUD canvas snaps to whole pixel sizes.** Each new font size makes the engine rasterize the glyphs again.
- **The Host tools tab is only refreshed while it is drawn.** Its rows read every piece of litter, every shelf and the item table.
- **Keep hook callbacks short**: they run inside the game's own calls, some of them many times a frame.

## Checks

```powershell
.\scripts\smoke-test.ps1            # two instances connect by themselves, then both logs are checked (PASS/FAIL)
.\scripts\check-size.ps1            # file size limits, after large changes (see CONVENTIONS.md)
.\scripts\check-repo.ps1            # versions, protocol table, CMake lists, includes, build-speed rules, README settings, game build, clang-format
.\scripts\check-log.ps1 <log>       # the smoke test's log checks on a saved log
.\scripts\check-exe.ps1             # after a game update: do the byte patterns still match the exe
```

Optional: `.\scripts\install-hooks.ps1` points `core.hooksPath` at `scripts/hooks`, whose pre-commit hook runs `check-size.ps1` on the staged files and blocks the commit on a FAIL (a WARN passes). `-Remove` turns it off, and `git commit --no-verify` skips it once.

## Package a release

```powershell
.\scripts\package.ps1
```

It writes `Desktop\GSSCoop-<version>.zip`: a `Win64` folder with UE4SS, `steam_api64.dll` and this build, to extract into `GSS2\Binaries`. The version comes from `k_mod_version` in `core/Version.h`.

Next to it, it writes `GSSCoop-<version>-symbols.zip` with the same `GSSCoop.dll`, its `GSSCoop.pdb` and `release.txt`. Crash dumps can only be read with the PDB of the exact build ([CRASHES.md](CRASHES.md)), so keep it. It never goes in the player zip.

The zip's `GSSCoop\release.txt` holds the version and the SHA-256 of `main.dll`. That is how the mod tells a release build from a dev build: when `deploy.ps1` copies another `main.dll` in later, the hash no longer matches and the Co-op tab says "dev build".

To publish it:

1. Bump `k_mod_version` (and `CHANGELOG.md`), then run `package.ps1`.
2. Make a GitHub release tagged `v<version>` (for example `v0.6.0-beta`) and upload the zip under the name `package.ps1` gave it. A pre-release is fine: the updater reads the whole releases list, not `/releases/latest`.
3. GitHub computes the asset's SHA-256 (the `digest` field) by itself. The updater refuses an asset without one.
4. Upload `GSSCoop-<version>-symbols.zip` to the same release as a second asset. The updater takes the asset named exactly `GSSCoop-<version>.zip`, so the symbols zip is never downloaded by players.

Players with `AutoUpdate=on` then see the new version on the main menu. The Update button downloads the zip into `%LOCALAPPDATA%\GSS2\Saved\GSSCoop\updates`, checks its size and SHA-256 against the API, and copies only the `Mods\GSSCoop` program files (`dlls\`, `ui\` and loose files such as `collect-logs.ps1`). The old files go to `updates\backup-<old version>\GSSCoop`, and the update takes effect after a restart. A release whose `UE4SS.dll` differs from the player's is not installed from the game; they get it by hand.

To try the updater without a newer release, build with a lower `k_mod_version` (for example `0.4.9`), deploy it and start the game: the latest real release is offered.

## Other scripts

| Script | What it does |
|---|---|
| `collect-logs.ps1` | Zips the UE4SS, GSSCoop and game logs, the newest game and UE4SS crash dumps and a `build.txt` naming the installed builds onto the Desktop. Ships with the mod. See [CRASHES.md](CRASHES.md). |
| `net-override.ps1` | Makes the game's network driver use plain IP instead of EOS P2P, for direct-IP tests. `-Remove` undoes it. Close the game first. |
| `dump-game.ps1` | Runs the UE4SS dumpers. See [RESEARCH-TOOLS.md](RESEARCH-TOOLS.md). |
| `find-class.ps1` | Prints a class from the newest header dump, or finds functions in the object dump. See [RESEARCH-TOOLS.md](RESEARCH-TOOLS.md#looking-things-up). |
| `trace-diff.ps1` | Compares two GSSTracer traces. See [RESEARCH-TOOLS.md](RESEARCH-TOOLS.md#comparing-traces). |
| `new-system.ps1` | Scaffolds the files for a new synced system. See [systems/ADDING.md](systems/ADDING.md). |

## Where to go next

- [ARCHITECTURE.md](ARCHITECTURE.md): how the mod is put together.
- [CONVENTIONS.md](CONVENTIONS.md): layout, size limits, C++ style and mod practices.
- [protocol.md](protocol.md): the wire format.
- [CRASHES.md](CRASHES.md): reading crash reports from players.
- [systems/ADDING.md](systems/ADDING.md): how to sync a new game system.
- [UE4SS-UPGRADE.md](UE4SS-UPGRADE.md): moving to a new UE4SS release.
