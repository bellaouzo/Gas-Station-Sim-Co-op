# UE4SS upgrade procedure

How to move `external/RE-UE4SS` to a new UE4SS release. GSSCoop and GSSTracer are C++ mods: they compile against the RE-UE4SS headers and call into `UE4SS.dll` at run time. The headers and the `UE4SS.dll` in the game must come from the same release, so the submodule, your install and every player's install move together.

## When to upgrade

Only when there is a reason:

- A game update that the pinned UE4SS can't handle ([GAME-UPDATE.md](GAME-UPDATE.md) step 8.6): UE4SS doesn't start, doesn't find the engine, or a hook it needs stops working.
- A UE4SS bug that hits the mod, or a UE4SS feature the mod needs.

A new release alone isn't one. After an upgrade, every player has to install UE4SS again by hand, because the in-game updater won't replace it (see [Release](#7-release)).

## How the repo uses UE4SS today

| What | Where | Notes |
|---|---|---|
| Headers and import library | `external/RE-UE4SS`, pinned to tag `v4.0.0` (commit `30afe5ff`) | The root `CMakeLists.txt` adds it with `add_subdirectory`. `mod/GSSCoop` and `mod/GSSTracer` link its `UE4SS` target and so inherit its compiler settings. No local patches: the submodule sits exactly on the tag. |
| Build configuration | `Game__Shipping__Win64` | Made by UE4SS's own CMake (`cmake/modules/Utilities.cmake`). It is the default `-Config` of `build.ps1`, `deploy.ps1` and `package.ps1`. |
| Its submodules | `deps/first/Unreal` (UEPseudo) and `deps/first/patternsleuth` | SSH URLs. UEPseudo needs a GitHub account linked to Epic Games; patternsleuth needs Rust ([BUILDING.md](BUILDING.md#requirements)). |
| The `UE4SS.dll` players run | The official release zip, extracted by hand ([README](../README.md#install) step 1) | Never one we build. ARCHITECTURE.md's "Pinned ABI" invariant says the same. |
| The release zip | `package.ps1` copies `dwmapi.dll`, `ue4ss\UE4SS.dll`, `LICENSE`, `UE4SS_SDK_Backends`, the stock mods and `mods.txt` from **your game install**, and `UE4SS-settings.ini` with `GuiConsoleVisible = 0` | So your install has to be the official release of the pinned tag. |
| The in-game updater | `core/update/UpdatePlan.cpp` (`is_ue4ss_dll`) and `platform/update/Updater.cpp` | It finds `ue4ss/UE4SS.dll` in the release zip and compares its SHA-256 with the installed one. When they differ it refuses: "it comes with another UE4SS, which has to be installed by hand", and logs how. |
| Bug reports | `collect-logs.ps1` writes the installed `UE4SS.dll` file version into `build.txt` | |
| The `.usmap` dump | `GSS2-<engine version>-<UE4SS commit>.usmap` | The last part is UE4SS's commit, not the game's. It changes with an upgrade even when the game didn't. |

## What depends on the UE4SS version

### The C++ ABI

UE4SS has no stable C++ ABI. The mods subclass `RC::CppUserModBase` (a vtable), call exported member functions, and use UE4SS and Unreal types by value. A mod built against other headers than the running `UE4SS.dll` can crash at load, or worse, run and read the wrong fields. Rules:

- Build the mods against the same tag as the `UE4SS.dll` in the game. A dev build of UE4SS (yours or a nightly) counts as another version.
- Don't change UE4SS's compiler settings for the mods. They come from linking the `UE4SS` target.
- Rebuild every C++ mod after the bump: GSSCoop (and `GSSCoopFast`) and GSSTracer. An old `main.dll` left in `Mods\` loads and may crash.

### The API the mods use

If the build breaks after the bump, it breaks in one of these. Only `mod/GSSCoop/src/game/`, `mod/GSSCoop/src/dllmain.cpp` and the GSSTracer files that aren't in the tests build include UE4SS (`check-repo.ps1` enforces it), so that is where to look.

| API | Used in |
|---|---|
| `CppUserModBase`: `on_unreal_init`, `register_keydown_event`, `register_tab` (ImGui tabs), the `ModName`/`ModVersion` fields, the `start_mod`/`uninstall_mod` exports | both `dllmain.cpp`, the Co-op and Host tools tabs (`game/ui/`) |
| `Hook::Register*Callback` for ProcessEvent, ProcessLocalScriptFunction, EngineTick, LoadMap and EndPlay, `Hook::FCallbackOptions`, `Hook::UnregisterCallback` | `game/engine/HookRegistry`, both `dllmain.cpp`, GSSTracer's `Tracer.cpp` |
| `UObjectGlobals::RegisterHook` and `UnregisterHook` (native hooks, stored on the `UFunction` itself) | `HookRegistry`, `Tracer.cpp` |
| `UObjectGlobals::ForEachUObject`, `StaticFindObject`, `FindAllOf`, `NewObject` | `game/engine/ObjectLookup.cpp`, GSSTracer's `BytecodeDump.cpp` |
| `UnrealInitializer::ShouldUseHashTables()` and `FUObjectHashTables` (internals) | `ObjectLookup.cpp` |
| `FFrame` (`Node()`, `Locals()`, `OutParms`), `UnrealScriptFunctionCallableContext`, `UFunction::GetScript()`, `FProperty::ExportTextItem` | `HookRegistry`, GSSTracer's `ParamText.cpp` and `BytecodeDump.cpp` |
| The Lua API: `RegisterKeyBind`, `NotifyOnNewObject`, the dumper functions | `mod/CoopProbe` (dumps, probes) |

### UE4SS-settings.ini

The mods need these keys. A new release may rename, move or change the default of any of them, so check the new file for each:

| Section | Key | Why |
|---|---|---|
| `[Hooks]` | `HookProcessInternal`, `HookProcessLocalScriptFunction`, `HookUObjectProcessEvent`, `HookEngineTick`, `HookLoadMap`, `HookEndPlay` = 1 | The hooks the mods register callbacks on. Off means the feature never fires, with no error. |
| `[Debug]` | `GuiConsoleEnabled = 1` | The Co-op and Host tools tabs live in the UE4SS window. |
| `[Debug]` | `GuiConsoleVisible = 0` | Keeps the Steam overlay on the game ([README](../README.md#install) step 2). `package.ps1` sets it in the zip. |
| `[CrashDump]` | `EnableDumping` | UE4SS's crash dumps ([CRASHES.md](CRASHES.md)). |
| `[ObjectDumper]` and `[CXXHeaderGenerator]` | `LoadAllAssetsBeforeDumpingObjects`, `LoadAllAssetsBeforeGeneratingCXXHeaders` | `dump-game.ps1 -Full` turns them on and back off by these names. |

### The dump formats

`check-hooks.ps1`, `diff-dumps.ps1`, `find-class.ps1` (`scripts/lib/HeaderDump.ps1`) and `dump-game.ps1` read UE4SS's own output: the object dump line `[addr] Type /Path/Pkg.Object:Member [n: ..] [sps: ..]`, the header blocks from `class X : public Y` to `}; // Size: 0x..`, and the dump file and folder names. If a new release changes them, those scripts find nothing rather than fail loudly, so check them after the first new dump (step 6).

## Steps

### 1. Pick the release

1. Read every release's notes from the pinned tag up to the new one on [UE4SS releases](https://github.com/UE4SS-RE/RE-UE4SS/releases): C++ API changes, settings, the install layout (where `Mods\` lives, which files the zip has) and build requirements (Visual Studio, CMake, Rust).
2. Note the tag and its commit. The README writes the short commit next to the tag.

### 2. Prepare

1. Work in the main checkout, on a branch of its own, with nothing else in flight.
2. No background agents may be building. The worktree slots under `../gsscoop-wt` link `external/RE-UE4SS` to the main checkout's folder, so all of them switch with it, and each rebuilds UE4SS (about 3 GB) at its next build.
3. Back up the game's `GSS2\Binaries\Win64\ue4ss\` folder (settings, `mods.txt`, the dev mods, your `GSSCoop.ini`) and `dwmapi.dll`, outside the game folder.
4. Move the current dumps aside (for example `research\dumps-ue4ss-v4.0.0\`), outside `research\dumps\`. A new dump of the same game build would overwrite them, and they are what step 6 compares against.

### 3. Bump the submodule

```powershell
git -C external/RE-UE4SS fetch --tags
git -C external/RE-UE4SS checkout v<new>
git -C external/RE-UE4SS -c url."https://github.com/".insteadOf="git@github.com:" submodule update --init --recursive
git add external/RE-UE4SS
```

Never edit files inside it. If the mod needs a change in UE4SS itself, that is a fork and an ADR, not a local patch.

### 4. Install the same release in the game

1. Download the official zip of the same tag and extract it into `Win64\`, as in the README's Install step 1.
2. Bring back from the backup: the `GSSCoop`, `GSSTracer` and `CoopProbe` lines of `mods.txt`, and `Mods\GSSCoop\config\`.
3. Compare the old and new settings, then set the keys from the table above:
   ```powershell
   git diff --no-index <backup>\UE4SS-settings.ini '<Win64>\ue4ss\UE4SS-settings.ini'
   ```
4. Check the file version: `(Get-Item '<Win64>\ue4ss\UE4SS.dll').VersionInfo`.

### 5. Rebuild and deploy

```powershell
.\scripts\build.ps1 -Reconfigure        # UE4SS's CMake changed; this builds all of UE4SS again
.\scripts\build.ps1 -Target GSSTracer
.\scripts\build.ps1 -Tests              # no UE4SS in them, but run them before handing anything over
.\scripts\deploy.ps1 -Mod GSSCoop
.\scripts\deploy.ps1 -Mod GSSTracer
.\scripts\deploy.ps1 -Mod CoopProbe
```

Fix compile errors and new warnings in the mod code (see [The API the mods use](#the-api-the-mods-use)), each fix in its own commit after the submodule commit. `GSSCoopFast.dll` has its own objects: run `build.ps1 -Fast` once too if you use it, or `deploy.ps1 -Fast` installs the old one, built against the old headers.

### 6. Test

1. **UE4SS starts:** start the game once and read `Win64\ue4ss\UE4SS.log`. It names the UE4SS version and the engine version (4.27), loads the C++ mods without errors, and its own pattern scans (GUObjectArray, FName, `EngineTickResolveMethod`) all resolve.
2. **The exe patterns:** `.\scripts\check-exe.ps1`. The mod's byte pattern is read from the game's exe, so a UE4SS bump shouldn't change the result; run it so that a later `[carwash]` warning isn't blamed on UE4SS.
3. **Smoke test:** `.\scripts\smoke-test.ps1 -KeepOpen`, press **Shift+F6** in both games, close them, then:
   ```powershell
   .\scripts\check-log.ps1 (Get-ChildItem '<Win64>\ue4ss\Mods\GSSCoop\logs\gsscoop-*.log')
   ```
   It must pass, with no `[hooks]` errors, no native hook left pending and no layout errors. The `[carwash] found ApplyBrushWashes by its bytes` line must be there.
4. **Dumps:** `.\scripts\dump-game.ps1`, then `-Full`. Compare with the dumps of step 2.4:
   ```powershell
   .\scripts\diff-dumps.ps1 -Old research\dumps-ue4ss-v4.0.0\build-<id>-full -New <id>
   .\scripts\check-hooks.ps1
   .\scripts\find-class.ps1 WashableCarMesh
   ```
   The game didn't change, so `diff-dumps.ps1` should list nothing. Changes everywhere mean UE4SS writes its dumps differently: fix the scripts that parse them before relying on them. `check-hooks.ps1` should give the same result as before the bump.
5. **GSSTracer:** F3, F2, do something small, F2. The trace must have its header and summary. Compare it with an old trace of the same action: `.\scripts\trace-diff.ps1 <old> <new> -Loose`. Press **Insert** and check `Mods\GSSTracer\bytecode\` fills.
6. **CoopProbe:** load a save, **Ctrl+F4**, then `.\scripts\compare-probe.ps1`.
7. **By hand, in two games:** the Co-op tab and the Host tools tab (Ctrl+O; the ImGui tabs are UE4SS API), the main menu's co-op buttons, keybinds firing only in the focused window, hosting and joining over Steam, and the short manual pass of [GAME-UPDATE.md](GAME-UPDATE.md#7-read-the-logs). Start a game with `AutoUpdate=on` and check the main menu still offers updates.

### 7. Release

1. `package.ps1` takes UE4SS from your game folder, so the zip now carries the new `UE4SS.dll`. Check the zip's `ue4ss\` against the official release: same files, `UE4SS.dll` byte for byte.
2. Players with `AutoUpdate=on` see the update, but the updater refuses it because the zip's `UE4SS.dll` differs from theirs. They have to extract the whole zip into `GSS2\Binaries` by hand. Say so at the top of the release notes, and keep `GSSCoop.ini` out of the overwrite.
3. If the new release renamed or moved files, update `package.ps1`'s file list, and `is_ue4ss_dll` in `core/update/UpdatePlan.cpp` with its tests, so the updater still finds and compares the DLL. Update the updater paragraph in [BUILDING.md](BUILDING.md#package-a-release) and the README's [Updating](../README.md#updating) section to match.
4. A UE4SS change is a reason for a minor version bump of the mod.

### 8. Record it

In the same change as the submodule commit or right after it (CONVENTIONS §6):

- **README:** the UE4SS badge, Install step 1 (the zip name), the UE4SS column of the `main (unreleased)` row of the compatibility table (`v<new> (<short commit>)`), and the `external/` line of the repo layout.
- **BUILDING.md** "Get the source", **GAME-UPDATE.md**'s "What depends on the game build" table and **ARCHITECTURE.md**'s "Pinned ABI" invariant: the version.
- **docs/findings.md:** the C++ build environment notes, if the requirements changed.
- **This file:** the pinned tag and commit in the first table, and anything that was missing from these steps.
- **CHANGELOG.md** (Unreleased): the new UE4SS version, that players must install it by hand, and the mod fixes it needed.
- Run `.\scripts\check-repo.ps1` and `.\scripts\check-size.ps1`.

## Going back

1. `git -C external/RE-UE4SS checkout v4.0.0` (or the previous tag), then the `submodule update` line of step 3.
2. Restore the game's `ue4ss\` folder and `dwmapi.dll` from the backup of step 2.3.
3. `.\scripts\build.ps1 -Reconfigure`, rebuild GSSTracer, and deploy both.
4. Move the old dumps back into `research\dumps\`.
