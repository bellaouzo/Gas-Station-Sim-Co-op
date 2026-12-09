# Building and testing

How to build GSSCoop from source, run the tests and package a release. Players don't need any of this; the [README](../README.md#install) covers installing a release.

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
```

`-Tests` builds only the unit tests. Run the plain build before deploying.

GitHub Actions runs the unit tests on every push and pull request (`.github/workflows/tests.yml`). It checks out only `external/enet`, since the mod build needs the private UEPseudo submodule.

## Run it in the game

```powershell
.\scripts\deploy.ps1 -Mod GSSCoop   # copies the build into ue4ss\Mods and adds its mods.txt line
.\scripts\launch-two.ps1            # two windows: left is the host, right is the client
.\scripts\launch-two.ps1 -Auto      # the same, but they host and join by themselves
```

`deploy.ps1 -Mod GSSCoop` does the README's install steps for GSSCoop (the files and the `mods.txt` line) for you. It expects the game in `D:\SteamLibrary\steamapps\common\Gas Station Simulator`; pass `-GameDir` if yours is elsewhere. `launch-two.ps1` needs Steam running.

## Checks

```powershell
.\scripts\smoke-test.ps1            # two instances connect by themselves, then both logs are checked (PASS/FAIL)
.\scripts\check-size.ps1            # file size limits, after large changes (see CONVENTIONS.md)
.\scripts\check-repo.ps1            # versions, protocol table, CMake lists, includes, README settings, clang-format
```

## Package a release

```powershell
.\scripts\package.ps1
```

It writes `Desktop\GSSCoop.zip`: a `Win64` folder with UE4SS, `steam_api64.dll` and this build, to extract into `GSS2\Binaries`.

## Other scripts

| Script | What it does |
|---|---|
| `collect-logs.ps1` | Zips the UE4SS, GSSCoop and game logs and the newest crash report onto the Desktop. Ships with the mod. |
| `net-override.ps1` | Makes the game's network driver use plain IP instead of EOS P2P, for direct-IP tests. `-Remove` undoes it. Close the game first. |
| `dump-game.ps1` | Runs the UE4SS dumpers. See [RESEARCH-TOOLS.md](RESEARCH-TOOLS.md). |
| `new-system.ps1` | Scaffolds the files for a new synced system. See [systems/ADDING.md](systems/ADDING.md). |

## Where to go next

- [ARCHITECTURE.md](ARCHITECTURE.md): how the mod is put together.
- [CONVENTIONS.md](CONVENTIONS.md): layout, size limits, C++ style and mod practices.
- [protocol.md](protocol.md): the wire format.
- [systems/ADDING.md](systems/ADDING.md): how to sync a new game system.
