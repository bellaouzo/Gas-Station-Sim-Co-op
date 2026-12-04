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

## Dump index (build 22000268, 2026-12-01)

The dumps are in `research/dumps/build-22000268/` (git-ignored). Regenerate them with `scripts/dump-game.ps1`.
- **Contents:** 1408 CXX headers, the object dump, `.usmap`, Lua types, and actor CSV.
- **Native module:** `GSS2.hpp` defines 867 native classes and structs.

Starting points per system (native unless marked *BP*):

| System | Classes |
|---|---|
| Game state / managers | `AGSSGameState` (*BP* `GSSGameState_BP`, `GSSGameState_BP_AiManger`), `AGlobalGameEventManager`, `UGlobalEventSubsystem`, `UGameManagerLibrary` |
| Save | `UGSSSaveGame`, `USaveSlot`, `USaveGameInstanceSubsystem`, `ASaveGameDataActor` (*BP* `DemoMapkaSaveGameActor_BP`), `UGSSStatSave`, per-DLC `USaveGame*ActorComponent` |
| Money / economy | `UAddMoneyGameAction`, `UMoneyTransferEvent`, `UPC_MoneyTransfer`, `UEconomyTracker`, `UEconomyTrackingSubsystem`, `UEconomyBlueprintLibrary`, `UStatKeeper`, `UFameManager` |
| Customers / AI | `AGSSNPAICharacterBase`, `AGSSNPAIManager`, `UAIManager`, `AAIVehicleController`, `UTrafficManagerSubsystem`, `UPathfindingManager`, `UDA_SpecificShoppingAITask`, `URushHourEvent` |
| Interaction / items | `IInteraction`, `UGSS_InteractionManager`, `AInteractableActor`, `AItem`, `AItemBox`, `AKeyItem`, `AGasStationProduct`, `AShelf`, *BP* `PickUpItem_Base` |
| Shop / checkout | `ACashShop`, `ACentralShop`, `UTaskCash`, *BP* `CashShop_BP`, `Cashing_Minigame`, `WBP_CashDesk_Widget` |
| Fuel | `AFuelStation`, `AFuelEnter` (*BP* `FuelEnter_*` per car type), `AFuelPistolBase`, `AFuelPriceBoard`, `UDA_FuelData`, `UAddGasStationFuelGameAction`, `UPC_FuelOrder` |
| Car services | `ACarWash*`, `ACarLift`, `UCustomerRepairCar`, `AVehiclePart` |
| Orders / deliveries | `UPC_OrderList`, `UPC_OrderPreset`, `UPC_DeliveryStatus`, *BP* `Delivery_Base`, `DeliveryMarker_BP` |
| Building / upgrades | `AInteractableBuilding`, `ABuildingBlueprint`, `UFeatureUpgrade`, `UDA_BuildingUpgrades`, `UPC_Upgrades`, *BP* `WBP_PlacingShelfs` |
| Employees | `UEmployeeTask`, `UEmployeeShift`, `UShiftsManager`, *BP* `Employee_Base` / `_Cash` / `_Fuel` / `_Cleaning` / `_Garage` |
| Quests / events | `UGSSQuest`, `UQuestSubsystem`, `UGSS_QuestManager`, `UTutorialManager`, `UGSSEvent`, `AQuestChallengeManager` |
| Trash / cleaning | `ATrashBin`, `ATrashItemBase`, `ADirtyDecal`, *BP* `DirtyActor_*` |
| Vehicles | `AGSSWheeledVehicle`, `APlayerVehicle`, `UNewVehicleMovementComponent`, `AWaterVehicle` |
| DLC managers | `ADLCAirstripManager`, `ADLCDriveInCinemaManager`, `ADLCTradingSystemManager`, `AJunkyardManager`, `URVCampManager`, `UDLCShadyDealsManager`, `APartyTime` |

**Note:** the "GameAction" classes (`UAddMoneyGameAction`, `USpawnEventGameAction`, `UUnlockItemGameAction`, ...) look like a central command pattern. They may be the cleanest place to hook authoritative changes.

## Trace 1: trash, customer spawn, fuel pump (GSSTracer, 2026-12-01)

- **File:** `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (git-ignored).
- **Hooks verified:** all three fire (raw E=9703, S=264443, N=62124 in about 13 s).

| Action | Hook candidates | Sync notes |
|---|---|---|
| Look at an item | `Item:DisplayInteractionInfo`, `Item:CanBeInteractable`, `Product:GetInteractionName` | Per-frame UI; local only |
| Pick up (LMB) | `PlayerCharacter_BP:Action_LPM_Pressed` → `ForceTraceLine` → `Item:SimpleInteraction`; `GSS_InteractionManager:OnHandleActorUpdated`, `GSSCharacterBase:SetHandleActor` | "Handle actor" = what the player holds. Replicate for held-item display and ownership locks |
| Throw (RMB minigame) | `Action_RPM_Pressed`, `Item:UseItem`, `00_TrashItem:UseItem`, `TrashItem:ReceiveHit`, `Product:HandleLanding`, `Product:BeginOverlapOnTrash` | Physics item → transform stream; trash-bin overlap = host-decided result |
| Customer leaves | `AIHumanBase_BP:DestroySelf`, `TaskBase:FinishEndTask`, `PathPoint:StopReservePathPoint`, `GSSWayPoint:EndPlayAITargetPoint` | Despawn is host-only |
| **Customer car spawns** | `AIManager_BP:TrySpawnVehicle` → `AIManager:TrySpawnVehicle` → `RandomCustomerVehicleAndCharacter` → `RandomCharacter` / `GenerateTasks` / `GenerateRandomTasks`; then `AI_Human:StartAI`, `TaskBase:StartTask` | **Host-only RNG**: suppress on clients, replicate the result |
| Customer drives in | `GSSWheeledVehicle:PreStartDriving` / `StartDriving`, `PathfindingManager:FindPath`, `NewVehicleMovementComponent:TryStartDriving` | Client replicas: interpolate, AI off |
| Fuel pump | `FuelStation_Bp:SimpleInteraction`, `FuelPistol:PistolUse` / `PutDownPistol`, `FuelStation_Bp:PistolUserChanged`, `FuelEnter:GetVehicleInventory`, `InteractableActor:GetCurrentUser` | Lock the pump per user; `GetCurrentUser` / `GetCurrentEmployee` already model "who uses this" |
| **Trunk loot roll** | `BackMask:RandomAwards` → `AwardMoney` / `AwardProduct` / `AwardDecoration`, `InventoryComponent:AddMoneyInventory`, `BackMask:SetLockDifficulty` | **Host-only RNG** |

## Traces 2-9 (GSSTracer, 2026-12-01, level 2 save)

All files are in `research/traces/` (git-ignored). The detailed analysis lives in the system docs.

| Trace | Doc | Headline |
|---|---|---|
| `fuel-price-change_board` | `fuel.md` | The price applies immediately; accepting closes and reopens the pumps, which sends queued customers home |
| `trash-throw-into-container`, `trash-bag-empty-bin-throw-container` | `interaction.md` | A bin is credited inside `Item:UseItem` at release; `TrashBin:EmptyTrash` spawns a bag actor |
| `shelf-restock_warehouse-and-hand` | `shop.md` | No boxes: `Shelf:AddProduct` + warehouse `RemoveSoftItem` |
| `register-checkout` | `shop.md` | The customer pays even on cancel or fail |
| `fuel-up-with-payment` | `fuel.md` | Payment is immediate at `FinishFuelMiniGame`, with no register |
| `customer-visit-angry` | `customers.md` | Anger came from a cancelled checkout; no patience timeout was seen |
| `pc-order-and-delivery` | `orders.md` | `TryOrderProducts`; goods move as whole inventories (truck → pallet → warehouse) |
| `close-station-sign`, `midnight-day-rollover` | `time.md` | Midnight has no end-of-day flow, only the sky event and hourly checks |

**Cross-cutting:** money lives on `AGSSPlayerState` (per player), and all customer income goes through `AIHumanBase_BP_C:Task Result` → `GSSPlayerState:AddMoney` (`money.md`).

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
  - **Separate save folders:** the shipping exe keeps the engine's `-saveddirsuffix=` and `UserDir=` switches. Read from its code: the saved dir is the user dir plus `Saved`, then `_<suffix>` when the suffix is not empty after dropping everything but letters, digits and `_`, then `/`. The user dir is the `UserDir=` value when given, else `%LOCALAPPDATA%\GSS2\` (the installed-game path). So `-saveddirsuffix=Client` gives `%LOCALAPPDATA%\GSS2\Saved_Client\` for saves, config and logs. Not yet confirmed in a running game.
- [x] **Native replication spike:** the client connects and gets a PC, then both crash (see attempt 4).
- [x] **Architecture decision:** B (custom sync). See above.
- [x] C++ build env:
  - UEPseudo access works once the EpicGames org invite is *accepted*. Before that its membership shows as "pending".
  - RE-UE4SS v4.0.0 builds with VS 2026 (MSVC 14.5x) and CMake 4.3 using the "Visual Studio 18 2026" generator. It needs Rust, which is installed.
