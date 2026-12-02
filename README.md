# Gas Station Simulator Co-op

A co-op mod for **Gas Station Simulator** (Steam app 1149620, Unreal Engine 4.27), built on [RE-UE4SS](https://github.com/UE4SS-RE/RE-UE4SS).

**Status:** milestone 1 is in progress. Players can see each other walk around the same station. Nothing else is shared yet. See `docs/ARCHITECTURE.md` for how it works and `docs/CONVENTIONS.md` for how the repo is organized.

## Compatibility

| GSSCoop | Game build (Steam) | UE4SS | Protocol |
|---|---|---|---|
| 0.1.0 (unreleased) | 22000268 | v4.0.0 (`30afe5ff`) | 4 |

Both players need the **same GSSCoop version**; the host rejects a different protocol.

## Playing (milestone 1)

1. **Install UE4SS v4.0.0.** Download the `UE4SS_v4.0.0.zip` release and extract it into `...\Gas Station Simulator\GSS2\Binaries\Win64\`, next to `GSS2-Win64-Shipping.exe`.
2. **Install GSSCoop:**
   - Copy `main.dll` into `Win64\ue4ss\Mods\GSSCoop\dlls\`.
   - Add the line `GSSCoop : 1` to `ue4ss\Mods\mods.txt`, above the `Keybinds` line.
   - Developers can do both with `.\scripts\deploy.ps1 -Mod GSSCoop` instead.
3. **Configure.** Start the game once to generate `ue4ss\Mods\GSSCoop\config\GSSCoop.ini`. Set your `Name`, and on the client set the host's `JoinAddress`.
4. **Load the map.** Both players load a save on the same map.
5. **Connect.** The host presses **F7**, and the client presses **F8**. Press the same key again to leave.
   - The host must allow UDP port 7777 through the firewall.
   - For internet play, the host must also forward UDP 7777 on their router.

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
| `scripts/` | `build`, `deploy`, `launch-two`, `check-size`, `net-override` |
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
- **CoopProbe keys:**
  - F5: log the pawn and net state.
  - F6: spawn a test cube.
  - F9: arm listen-hosting on the next save load.
  - F10: join.
  - F11: run every UE4SS dumper.

  Each instance logs to `Mods\CoopProbe\probe-<role>.log`.
