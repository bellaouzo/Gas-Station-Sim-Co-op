# Findings

## Install facts (checked 2026-12-01, Steam build 22000268)

- **Engine:** UE **4.27**. The exe carries the UTF-16 string `++UE4+Release-4.27`.
- **Exe:** `GSS2\Binaries\Win64\GSS2-Win64-Shipping.exe` (≈96 MB). Internal project name **GSS2**.
- **Content:** a single `GSS2\Content\Paks\pakchunk0-WindowsNoEditor.pak` (5.4 GB).
  - Pak version 11, zlib compression, **not encrypted** (zero key GUID, unencrypted index).
  - Movies sit loose in `GSS2\Content\Movies\`.
- **No PDB shipped.** It's listed in `Manifest_DebugFiles_Win64.txt` but not installed, so the UE4SS reflection dumps are our "symbols".
- **Networking compiled in:**
  - `UIpNetDriver`, `USteamNetDriver`, `UNetDriverEOS`, `UNetDriverGOG`, `BeaconNetDriver`, `DemoNetDriver`.
  - Online subsystems: Steam, EOS, EOSPlus, GOG, Null.
  - `steam_api64.dll` (Steamworks v155) and `EOSSDK-Win64-Shipping.dll` ship with the game.
- **Native C++ gameplay classes seen in the exe** (Blueprints probably subclass these):
  - `GSSGameInstance`, `GSSGameState`, `GSSPlayerController`, `GSSPlayerCharacter`, `GSSPlayerState`.
  - `GSSVehicle`, `GSSWheeledVehicle`, `GSSQuest(s)`, `GSSEvent`, `GSSStatHolder`.

## Config (extracted from the pak)

From `GSS2/Config/DefaultEngine.ini` (the same values appear in `OnlineSubsystemsConfig/SteamEngine.ini`):

```ini
GameInstanceClass=/Game/Blueprints/GSSGameInstance_BP.GSSGameInstance_BP_C
GameDefaultMap=/Game/Maps/MenuMap/MainMenu4/Menu_Map4.Menu_Map4
GlobalDefaultGameMode=/Game/Blueprints/GSS2GameMode_BP.GSS2GameMode_BP_C
[/Script/Engine.GameEngine]
+NetDriverDefinitions=(DefName="GameNetDriver",DriverClassName="OnlineSubsystemEOS.NetDriverEOS",DriverClassNameFallback="OnlineSubsystemUtils.IpNetDriver")
[/Script/OnlineSubsystemEOS.NetDriverEOS]
bIsUsingP2PSockets=true
[OnlineSubsystem]
DefaultPlatformService=EOSPlus
NativePlatformService=Steam
```

**Consequence:** `?listen` uses EOS P2P sockets, which need an EOS login the game never performs (`bUseEAS=false`), so listening fails.

**Fix:** `scripts/net-override.ps1` sets `bIsUsingP2PSockets=False` in the per-user `Engine.ini`. With that, NetDriverEOS passes through to IpNetDriver.

## Runtime (CoopProbe, 2026-12-01)

- UE4SS boots cleanly. Lua mods, keybinds, hooks and `NotifyOnNewObject` all work.
- **Gameplay map:** `/Game/DriveableCar_basic/Maps/DemoMapka`. **Menu map:** `/Game/Maps/MenuMap/MainMenu4/Menu_Map4`.
- **Controller:** `/Game/Blueprints/GSSPlayerController_BP.GSSPlayerController_BP_C`
- **Pawn:** `/Game/Blueprints/PlayerCharacter_BP.PlayerCharacter_BP_C`
- **Game mode:** `/Game/Blueprints/GSS2GameMode_BP.GSS2GameMode_BP_C`
- **Menu:** uses a plain `PlayerController` with pawn `/Script/GSS2.MainMenuPawn`. So the native script package is **`/Script/GSS2`**.
- **Actor spawning:** a `StaticMeshActor` spawned with `/Engine/BasicShapes/Cube.Cube` works (F6). Puppets are feasible.
- **Spike attempt 1 (F9, default config): failed.**
  - The map reloaded with a new PC and pawn, but the net mode stayed `Standalone` (listen failed).
  - About 0.6 s later the game travelled to `Menu_Map4`, then crashed on the GameThread with `EXCEPTION_ACCESS_VIOLATION reading 0xffffffffffffffff`. This happened twice.
  - **Cause of the listen failure:** the EOS P2P config above.
  - **Cause of the crash:** not yet known. It's either the game's failure path or the probe's 1 Hz log (the log was ON).

- **Spike attempt 2 (F9 after `net-override.ps1`): listen works.**
  - The log shows `map=/Game/DriveableCar_basic/Maps/DemoMapka net=ListenServer`, with no crash. So the attempt-1 crash came from the EOS listen-failure path.
  - **But** `open <map>?listen` reloads the map without the game's save loading, so you get a new game (intro cutscene).
  - **Next:** F9 now *arms* hosting and adds `listen` to the menu's own `OpenLevel` options when a save is loaded (UE4SS v4.0.0 param rewrite).

- **Spike attempt 3:** the host side works.
  - The menu loads a save via `GameplayStatics:OpenLevel(LevelName=DemoMapka, Options='DemoMapka')`.
  - Rewriting Options to `DemoMapka?listen` loads the save **and** gives `net=ListenServer`.
  - The join test was invalid: **UE4SS keybinds fire in every running instance regardless of focus**, so F10 also made the host `open 127.0.0.1`.
  - Both instances also share one `UE4SS.log`, which gets interleaved.
  - **Fix:** `launch-two.ps1` sets `GSSCOOP_ROLE` per process. CoopProbe gates F9/F10 by role and writes `probe-<role>.log`.
  - The same keybind problem will apply to the C++ mod. Check window focus (`GetForegroundWindow` == own process) there.

- **Spike attempt 4 (roles fixed): the client connects, then both sides crash.**
  - 02:13:41: the client runs `open 127.0.0.1`.
  - 02:13:45: the client loads DemoMapka from the server, and the host creates a 2nd `GSSPlayerController_BP_C`.
  - 02:13:49: **both** processes crash with `EXCEPTION_ACCESS_VIOLATION reading 0x0`, inside game code.
    - The host stack has no UE4SS frame and shows deep BP-VM recursion.
    - The client stack runs through ProcessEvent.
  - So the transport works (IpNetDriver through NetDriverEOS passthrough). The game's Blueprints are not written for a second player or for running as a net client.

## Architecture decision: **B (custom sync layer)**

Native replication connects but crashes both host and client within 4 s, inside the game's own logic. There's no PDB, and every gameplay BP would need patching.

So:
- **Each player runs a normal standalone game.**
- **The GSSCoop C++ mod syncs state over its own ENet connection**, with the host authoritative.
- Remote players are puppet actors. Spawning them is proven by F6.

The `bIsUsingP2PSockets=False` override is no longer needed for B. Keep the script around in case native replication is revisited.

## To fill in (Phase 0/1)

- [x] UE4SS boots cleanly.
- [x] Gameplay map name: `/Game/DriveableCar_basic/Maps/DemoMapka`
- [x] Concrete classes at runtime (see above).
- [x] Script package: `/Script/GSS2`
- [x] Test actor spawn (F6) works with `/Engine/BasicShapes/Cube.Cube`.
- [x] Two instances on one PC: yes, using `launch-two.ps1` (with `steam_appid.txt`).
- [x] **Native replication spike:** the client connects and gets a PC, then both crash (see attempt 4).
- [x] **Architecture decision:** B (custom sync). See above.
- [x] C++ build env:
  - UEPseudo access works once the EpicGames org invite is *accepted*. Before that its membership shows as "pending".
  - RE-UE4SS v4.0.0 builds with VS 2026 (MSVC 14.5x) and CMake 4.3 using the "Visual Studio 18 2026" generator. It needs Rust, which is installed.
