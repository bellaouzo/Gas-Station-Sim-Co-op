# Building, expansion and the tech tree

> **Status:** draft (static: dumps and bytecode; not traced).
> **Sources:** dump build `research/dumps/build-22000268-full` (`GSS2.hpp`, `TechTree.hpp`, BP headers, `bytecode/`, `UE4SS_ObjectDump.txt`). Only `2026-12-01_close-station-sign.log` touches this system (unlock-tag reads; see Flow).
> **Needed by:** "Expansion purchases and area unlocks" (Up Next), and later building upgrades, placement and decorations on the "Station Building & Upgrades" list.

## Summary

The player grows the station in three ways. **Building upgrades** raise a building's level (gas station, workshop, warehouse, car wash, DLC buildings) from the PC upgrade tree. **Area and decoration unlocks** are bought on the PC "decorations" tab: a camera flies to a sector and buying it streams in a sublevel. **Placement** moves shelves and decorations in construction mode.
All three change the world for everyone, cost money and are saved, so in co-op the host must run every purchase and every client must replay the result.

Key findings:
- **A building upgrade is one native call: `InteractableActor:SetActorLevel(Level, bLoadedFromSaveGame, bNewVersion)`.** The tech tree (`BP_TechTreeManager_C:UnlockCurrentTechnology`) and the older PC tabs (`P_PC_Workshop_C:PayForWorkshop`, `P_PC_Warehouse_C:PayForWarehouse`) all end there. The per-level data (`FMapIndependentBuildingSublevels`) lists sublevels to load and unload, items to unlock, `UGameAction`s to run and a cutscene. So the visible change is mostly **level streaming**, driven natively from that call *(hypothesis: no BP caller of the streaming exists)*.
- **An area unlock is a map name added to `AGSSGameState.UnlockedMaps`.** `PC_DecorationBase_WBP_C` pays, adds the name, fires `GSSGameState.OnMapUnlocked` and `GlobalEventSubsystem.OnDecoractionCameraBought` and `OnBuildingUpgraded`, then the camera calls `DecorationCamera:LoadDecorationLevel`, which runs `GameplayStatics:LoadStreamLevel`. 58 `DecorationCamera_BP_C` sectors exist on the main map.
- **The tech tree is not saved on its own** *(hypothesis)*. `UGSSSaveGame` has building levels (`FSavedGasStation`) and `UnlockedMaps`, but no technology list. `WBP_TechTreeSlot_C:CheckTechnologyByBuildingsLevel` calls `TechTreeManager:UnlockTechnology` from the current building levels, so the tree is rebuilt from levels. The manager is a component on each player character (`AGSSPlayerCharacter.TechTreeManager`), so a client's tree follows its own world's building levels.
- **Purchases pay with `GSSPlayerState:AddMoney`** (with a multiplied amount, probably negative *(hypothesis)*), not `SubtractMoney`. The `MoneyShare` wallet watcher already catches it. But today a client that buys an upgrade pays the shared wallet while the upgrade happens only on its own machine.
- **Best detector:** poll `CurrentActorLevel` of every building in `AGSSGameState.Buildings` plus the length of `UnlockedMaps`, `UnlockedFeatures` and `DecorationsHidden`. Each is one int or array read, and the poll catches native writers. `GlobalEventSubsystem.OnBuildingUpgraded(BuildingType, NewBuildingLevel, bLoadedFromSave)` is the matching event if a delegate binding is preferred.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AInteractableActor` | native | Base of every building. Holds the level (`CurrentActorLevel`, `MaxActorLevel`), `MapsToLoad` / `MapsToUnload`, and `SetActorLevel`, `UpdateMesh`, `LoadMaps`, `UnloadMaps`, `PerformUpgradeActions`, `UnlockItems`, `LoadAndPlayEventDisplay`, `GetBuildingDataToLoad_Unload`, `SetNewAdditionalFeature`, `CheckIfCanBuyAddtionalFeauture`. Delegate `OnActorLevelChange(ActorLevel)` |
| `APlaceableActor : AInteractableActor` | native | Anything the player can move: `bConstructionMode`, `CompatibileAreas` (`EBuildingAreaType`), `ConstructType`, snapping, `StartMovingActor`, `PlaceActor`, `EnableGhostMode`, `CanBeSpawned` |
| `AInteractableBuilding : APlaceableActor` | native | Buildings and station furniture (shelves, pumps, registers, trash bins and decorations all derive from it). `Ruins`, `BuildingState` (`EBuildingPathStationState`), `bIsBuildingOpen`, `OpenCloseBuilding`, `CanBeUnblocked` |
| `ACentralShop` (`Gas_Station_1_BP_C`), `AGarage` (`Garage_BP_C`), `ACarWash`, `AMagazine`, `APartySpot`, `AIceCreamBuilding`, DLC buildings | native, BP | The upgradeable buildings. The BPs override `UpdateMesh`, `LoadGameBeginPlay` and `PostLoadMapsBlueprintEvent`. `Gas_Station_1_BP_C` also swaps the roof sublevel (`GetNewRoofLevel`, `CentralShop.RoofLevelName`) |
| `UDA_BuildingUpgrades` (`AGSSWorldSettings.BuildingUpgrades`), `UDA_SpecificBuildingUpgrade` (`DA_GasStation_DemoMapka`, `DA_Workshop_DemoMapka`, ...) | native data | Per building type: `UpgradeLevels` (`FMapIndependentBuildingSublevels`), `StorageUpgrades`, path stations to refresh, car lifts, rental spots. `UBiomsFunctionLibrary:GetSpecificBuildingUpgradesInfo` |
| `UTechTreeManager` (TechTree plugin) and `BP_TechTreeManager_C` | native and BP component | On `PlayerCharacter_BP_C`. `TryToUnlockTechnology`, `UnlockTechnology`, `LockTechnology`, `IsTechnologyUnlocked`, `HasUnlockedParents`, `AssignTechTree`, delegate `OnTechnologyUnlockStateChanged`. BP adds `CheckUnlockCost`, `TryPayTechnologyCost`, `PayCost`, `UnlockCurrentTechnology` |
| `UTechnologyTree`, `UTTTechNode`, `UTechnologyAsset` and `BP_AdvencedTechnologyAsset_C` (`TA_GasStation_01`..`04`, `TA_CarWash_01`..`05`, `TA_WareHouse_01`..`03`, DLC sets) | plugin data | One node per building level: `Building` (soft actor ref), `BuildingLevel`, `Cost`, `CostCP`, `RequiredItems`, `BuildingLevelNeeded`, `UnlockTag`, `DLCType`, `AchievementToUnlock` |
| `WBP_UpgradesParent_C : UPC_Upgrades`, `WBP_TestUpgradeTree_2_0_DemoMapka_C`, `WBP_TechTreeSlot_C` | BP widgets | The PC upgrade tab. The level-up button calls `TryToUnlockTechnology` |
| `P_PC_Workshop_C`, `P_PC_Warehouse_C` | BP widgets | Older (or parallel) level-up buttons: `PayForWorkshop` / `PayForWarehouse` check `CanBePaid_Tag`, pay and call `SetActorLevel`. Data from `ST_UpgradeBuildings` rows |
| `ACameraUnlockBase`, `ADecorationCamera` (`DecorationCamera_BP_C`) | native, BP | Area and decoration sectors (`Camera_GS_Front_LVL1_Sector`, `Camera_Picnic_Sector_0`, `Camera_FerrisWheel`, ...). `DecorationMaps`, `LoadDecorationLevel`, `UnloadDecorationLevel`, `IsDecorationAcquired`, `GetNextDecorationMapToUnlock` |
| `AUpgradeStationCamera` (`UpgradeDecorationCamera_BP_C`, 5 on `Logic_Main`) | native, BP | Building-upgrade sublevels: `UpgradingMaps` (`FUpgradingMap`: map, map to unload, path stations, ruins to remove), `UnblockMap(MapName, EnablePostprocess)` (BP event: stream in, stream out, unlock path points), `GetUnlockMapInfo`, delegate `OnUpgradingProcessFinished` |
| `PC_DecorationBase_WBP_C`, `DecorationManagementContainer_WBP_C`, `DecorationManagementEntry_WBP_C`, `PC_CollectedStuff_WBP_C` | BP widgets | Buy a sector (`FUnblockMapStruct`: `Price`, `BuildingBlueprintsNumber`, `MinLevelToUnlock`, `RequiredTag`, `NameOfDLC`, `bIsExtraFeature`), and show or hide owned decorations |
| `WBP_CampersStatus_C` | BP widget | RV DLC: buying a camper also adds to `UnlockedMaps` and streams levels |
| `ABuildingBlueprint : AProduct` | native item | "Blueprint" items that some unlocks consume (`BuildingBlueprintsNumber`, `GSSFunctionLibrary:RemoveFromPlayerInventories`) |
| `UFeatureUpgrade`, `FAdditionalUpgrades` (data table `AdditionalUpgrades`) | native data | Extra features (`AutomaticValve`): `Cost`, `LevelOfBuildingRequired`, `LevelToLoad` / `LevelToUnload`. Owned names live in `AGSSGameState.UnlockedFeatures`; read by `GSSGameState:CheckIfFeatureOwned` (`FuelWheel_C`, `GoToFuelMagazine_C`) |
| `UActionManagerSubsystem` | native world subsystem | Unlock tags: `UnlockableUIStates` (`EUnlockableUIState`: hidden, locked, unlocked) and `UnlockableGameplayStuffStates`. `SetUnlockableUIPartState`, `SetUnlockableGameplayStuffState`, `GetUnlockableUIState`, `IsGameplayStuffUnlocked`, `HandleAction`. Delegates `OnNewUnlockableUIStateSet`, `OnNewGameplayStuffUnlockStateChanged` |
| GameActions used by upgrades | native | `ULoadLevelGameAction` / `UUnLoadLevelGameAction` (`LevelName`), `UUnlockItemGameAction`, `ULockUnlockItemGameAction`, `ULockUnlockGameplayStufGameAction`, `USetUnlockableUIStateGameAction`, `UEnableGasStationGameAction`, `UAddGasStationFuelGameAction`. `UGameAction.bShouldPlayOnGameLoaded` decides which ones run again on load |
| `UGlobalEventSubsystem` | native | `OnBuildingUpgraded`, `OnDecoractionCameraBought`, `OnMovableDecorationPlaced` / `Removed`, `OnPlaceableActorInitialized` / `DeInitialized`, `OnRuinsRemoved` |
| `UUpgradeBuildingObjective` | native | Quest step bound to `OnBuildingUpgraded` (`MainGame_Q_77_UpgradeGasStationToLevel5`) |
| `ACustomizationHousePart` (`Customization_Wall_BP_C`, `_Door_`, `_Window_`, `_Roof_`, `_Pillar_`) | native, BP | Walls and their paint and wallpaper (`SetWallColour`, `PaintingWall`, `ChangePaintType`). Listed in `AGSSGameState.CustomizationHouseParts`. Belongs with maintenance and painting |
| `ARuins`, `ARuinSpawner` | native | Rubble that blocks buildings and sectors (`AInteractableBuilding.Ruins`, `FUpgradingMap.RuinsToRemove`). Cleared with the digger (`Ruins:SetStageLevel` from `Digger_BP_C`) |
| `AGSSPlayerCharacter` | native | Construction mode lives here: `SpawnGhostInteractableActor`, `ClearHandleActor(bClearConstructorModeLeftovers)`, snap and rotate actions. The piece being placed is the handle actor (`interaction.md`) |
| Enums (`GSS2_enums.hpp`) | | `EBuildingType` (`MAIN_STATION`, `WORKSHOP`, `WAREHOUSE`, `CAR_WASH`, ...), `EUpgradeBuildingType`, `EBuildingAreaType`, `EBuildingPathStationState`, `EDecorationCameraType`, `EUnlockableUIState`, `EUnlockableGameplayStuffState`, `EConstructType` |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AInteractableActor.CurrentActorLevel` (0x368), `MaxActorLevel` (0x364) | int32 | **Building level.** One per building actor | `SetActorLevel` |
| `AInteractableActor.MapsToLoad` (0x3D0), `MapsToUnload` (0x3E0), `LoadUUID` / `UnloadUUID` (0x3F0 / 0x3F4) | names, int32 | Sublevels for the current level, and the latent-action ids of the stream calls | `GetBuildingDataToLoad_Unload` during `SetActorLevel` *(hypothesis)* |
| `AGSSGameState.Buildings` (0xB70), `CentralShop` (0xB38), `Garage` (0xB40), `Magazine` (0xB48), `CarWash` (0xB50), `IceCreamBuilding` (0xB58), `PartySpot` (0xB60) | actor refs | Where to find the buildings to poll | `AddInteractableBuilding` at begin play |
| `AGSSGameState.UnlockedMaps` (0x8A0) | `TArray<FName>` | **Bought sectors, decorations and campers** (sublevel names) | `PC_DecorationBase_WBP_C`, `WBP_CampersStatus_C` add a name |
| `AGSSGameState.MapsToUnload` (0x8B0) | `TArray<FName>` | Sublevels hidden by later purchases | purchases *(hypothesis)* |
| `AGSSGameState.UnlockedFeatures` (0x8C8) | `TArray<FName>` | Owned extra features | `SetNewAdditionalFeature` *(hypothesis)* |
| `AGSSGameState.DecorationsHidden` (0x908) | `TArray<FName>` | Owned decorations the player hid | decoration management tab |
| `AGSSGameState.BoughtDecorationAmount` (0xA5C) | int32 | Count for achievements | decoration purchase |
| `AGSSGameState.CustomizationHouseParts` (0x800), `GasStationSections` (0x820), `GroundDecorationAreas` (0x830) | arrays | Walls, sections, build areas | map load |
| `UActionManagerSubsystem.UnlockableUIStates` (0x50), `UnlockableGameplayStuffStates` (0x60) | tag arrays | Which tabs, buttons and gameplay features are unlocked | tutorial and quest steps, upgrade actions |
| `UTechnologyTree.UnlockedTechnologies` (0x1C0) | map | Tech nodes shown as owned | `UnlockTechnology`; rebuilt from building levels *(hypothesis)* |
| `APlaceableActor.bConstructionMode` (0x401), `CurrentSnapPoint` (0x480), actor transform | bool, ptr | A piece being placed and where it ends up | `StartMovingActor`, `PlaceActor` |
| Save `UGSSSaveGame.SavedGasStation` (`GasStationLevel`, `GarageLevel`, `MagazineLevel`, `CarWashLevel`, `PartySpotLevel`, `PartyTimeLevel`, `RoofLevelName`) | ints, name | **Saved building levels** | `GSSGameInstance:SaveGasStation` |
| Save `UGSSSaveGame.UnlockedMaps`, `UnlockedFeatures`, `DecorationsHidden`, `MapsToUnload`, `BoughtDecorationAmount` | arrays | **Saved unlocks** | `SaveMaps`, `SaveAdditionalUprades`, `SaveDecorations` |
| Save `SavedUnlockableUITags`, `SavedUnlockableGameplayStuffTags`, `SavedWalls`, `SavedDecorations`, `SavedShelves`, `SavedRuin`, `SavedRuinSpawner` | arrays | Unlock tags, walls, placed pieces, rubble | `SaveActionManagerSubsystem`, `SaveDecorations`, ... |

Everything above is saved, and joining loads the host's save, so a joiner starts in step. Only changes made during a session need sync.

## Flow

All from bytecode, not traced.

### Building upgrade through the tech tree

1. `WBP_TestUpgradeTree_2_0_DemoMapka_C` (the level-up button event in its ubergraph) calls `BP_TechTreeManager_C:TryToUnlockTechnology(Technology)`.
2. Ubergraph: `TechTreeManager:IsTechnologyUnlocked`, `TechTreeManager:HasUnlockedParents`, then `CheckUnlockCost` and `TryPayTechnologyCost` (`GSSFunctionLibrary:CanBePaid_Tag`, `IsDLCEnabled`, building level, required items, contract points).
3. `BP_TechTreeManager_C:PayCost`: `GSSPlayerState:AddMoney` (`Cost` times a factor), `GSSPlayerState:AddContractPoints` (`CostCP`), `GSSFunctionLibrary:RemoveFromPlayerInventories` (`RequiredItems`).
4. `BP_TechTreeManager_C:UnlockCurrentTechnology`: `TechTreeManager:UnlockTechnology`, achievement (`NativeHandleAchievement`), then **`SetActorLevel(BuildingLevel)` on the asset's `Building`**, then `OnTechnologyUnlock`.
5. Native `InteractableActor:SetActorLevel` *(hypothesis, from the fields and function names)*: reads the level's `FMapIndependentBuildingSublevels`, streams `SubLevelsToLoad` / `SubLevelsToUnload` (`LoadMaps` / `UnloadMaps`), `UpdateMesh` (BP), `UnlockItems`, `PerformUpgradeActions`, `LoadAndPlayEventDisplay` (the upgrade cutscenes: the `GasStationUpgrade` and `GarageUpgrade1` level sequences), fires `OnActorLevelChange` and `GlobalEventSubsystem.OnBuildingUpgraded`. `AUpgradeStationCamera:UnblockMap` may run here too, for sector maps tied to the building.
6. Listeners: `UUpgradeBuildingObjective:OnBuildingUpgraded` (quests), tech-tree widgets (`OnTechnologyUnlockStateChanged`).

`P_PC_Workshop_C:PayForWorkshop` and `P_PC_Warehouse_C:PayForWarehouse` do steps 2-4 in one function (`CanBePaid_Tag`, `AddMoney`, `SetActorLevel(GetActorLevel + 1)`).

### Area or decoration unlock (PC decorations tab)

1. The player browses sectors; `PC_DecorationBase_WBP_C:Get Next Camera` moves the view (`CameraUnlockBase:ActivateCamera`, `SetViewTargetWithBlend`).
2. Buy (event in `ExecuteUbergraph_PC_DecorationBase_WBP`; which bound event is the buy is open): `GSSPlayerState:GetMoney`, `Check if Enough BPs`, `GSSPlayerState:AddMoney` (`UnblockMapStruct.Price`), `RemoveFromPlayerInventories` (blueprint items), `StatKeeper:AddValue`.
3. `Array_AddUnique` to `GSSGameState.UnlockedMaps`, broadcast `GSSGameState.OnMapUnlocked`, `GlobalEventSubsystem.OnDecoractionCameraBought`, `GlobalEventSubsystem.OnBuildingUpgraded`. `TrafficManagerSubsystem:UpdateCurrentTrafficImpact` (decorations raise traffic).
4. `DecorationCamera:LoadDecorationLevel(LevelName, UUID)` (BP `DecorationCamera_BP_C`): `GameplayStatics:LoadStreamLevel`, `LoadDependingMaps`, and `UnloadStreamLevel` for levels it replaces (`DecorationCamera:UnloadCollidingLevels`).
5. Listeners: `ToiletDoor_BP1_C:OnMapUnlocked_Event_0`, PC widgets.

On load, `GSSGameState_BP_C`'s ubergraph streams every name in `UnlockedMaps` and unloads `MapsToUnload` *(hypothesis from the props it touches)*.

### Unlock tags (traced, passive)

`close-station-sign.log` 2.617: `TutorialVolume:OnOverlapBegin` sets a UI tag natively (no `SetUnlockable*` UFunction call), which fires `OnNewUnlockableUIStateSet` in `WBP_QuestHolder_C`, `TabWidget_C`, `GSS_PlayerOverlay_WBP_C`. Each one then calls `ActionManagerSubsystem:GetUnlockableUIState`. `OpenGasStation_C:CanBeInteractable` reads it every frame. Unlock tags are tutorial and quest gating; they belong with `quests.md`, but upgrade actions can set them too.

### Placement (construction mode)

Native and untraced. The piece becomes the player's handle actor (`AGSSPlayerCharacter:SpawnGhostInteractableActor` for a new one, `PlaceableActor:StartMovingActor` for an existing one). `PlayerCharacter_BP_C` drives snapping (`PlaceableActor:ChangeSnapGridValue`, `ChangeSnapRotationValue`, `GetCurrentGridRotationValue`). `PlaceableActor:PlaceActor` commits; `GlobalEventSubsystem.OnMovableDecorationPlaced` and `OnPlaceableActorInitialized` fire *(hypothesis)*. `WBP_PlacingShelfs_C` and `WBP_PlacingDecorations_C` only show key hints.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| **Building watcher:** read `CurrentActorLevel` of each actor in `AGSSGameState.Buildings`, twice a second | poll | **Host:** the main detector. A level that rose goes out as `BuildingLevel`. Catches every caller, native or BP |
| **Unlock watcher:** lengths (then contents) of `AGSSGameState.UnlockedMaps`, `UnlockedFeatures`, `DecorationsHidden`, `MapsToUnload` | poll | **Host:** new names go out as `MapUnlocked` / `FeatureUnlocked` / `DecorationVisibility` |
| `InteractableActor:SetActorLevel` | post | **Host:** optional instant hint (the poll stays the source of truth). Called from BP bytecode, so per ADR 0002 it can be observed but not skipped |
| `BP_TechTreeManager_C:TryToUnlockTechnology` | pre | **Client:** block; send `UpgradeRequest(techAsset)` |
| `P_PC_Workshop_C:PayForWorkshop`, `P_PC_Warehouse_C:PayForWarehouse` | pre | **Client:** block; send `UpgradeRequest` by building type |
| `PC_DecorationBase_WBP_C` buy event, `WBP_CampersStatus_C` buy event (names to trace) | pre | **Client:** block; send `UnlockRequest(mapName)` |
| `PlaceableActor:PlaceActor` | post | **Host and client:** send the final transform (`PiecePlaced`). Later work |
| `ActionManagerSubsystem:SetUnlockableUIPartState`, `SetUnlockableGameplayStuffState` (or poll the two tag arrays) | post or poll | **Host:** `UnlockTags` diff. Mostly the tutorial, `quests.md` |
| `UpgradeBuildingObjective:OnBuildingUpgraded` | none | Don't use as the detector: it only exists while that quest step is active |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Can this upgrade or unlock be bought (money, contract points, blueprint items, building level, DLC, tag) | **host** re-runs the game's own check (`CheckUnlockCost`, `CanBePaid_Tag`) | Show the button from mirrored state; send a request |
| Paying | **host** (its wallet is the shared one, `money.md`) | Never pay locally; the wallet arrives as `MoneyState` |
| Building level | **host** runs the real `SetActorLevel` | Apply `BuildingLevel`: call `InteractableActor:SetActorLevel` under a guard, `bLoadedFromSaveGame` per the trace below |
| One-shot upgrade side effects (mails, notifications, money or fuel GameActions, achievements, quest progress) | **host** | Must not run them twice. If the client replays `SetActorLevel` with `bLoadedFromSaveGame = true`, only actions with `bShouldPlayOnGameLoaded` should run *(hypothesis)* |
| Sector or decoration unlock | **host** | Add the name to `UnlockedMaps`, call `DecorationCamera:LoadDecorationLevel` on the matching camera (or `GameplayStatics:LoadStreamLevel` directly), broadcast `OnMapUnlocked` locally |
| Tech tree display | derived from building levels | Nothing extra if the slot check rebuilds it *(verify)* |
| Placement and transforms of shelves and decorations | **host** | Send the result; apply the host's transform |
| Unlock tags | **host** | Apply `UnlockTags` |
| Upgrade cutscenes | each machine, cosmetic | Play it, or skip it with the load path |

## Sync design (draft)

Requests use the existing action framework (`ActionRequest` / `ActionResult` / `ActionApplied`, protocol section "Actions"). State goes host to all as its own messages, so a joiner can get a snapshot.

| Message | Dir | Channel | Fields |
|---|---|---|---|
| UpgradeRequest (action) | C to H | reliable | `str techAssetPath` (tech tree) or `u8 buildingType` + `i32 targetLevel` (PC tabs) |
| UnlockRequest (action) | C to H | reliable | `str mapName` (sector, decoration or camper) |
| BuildingLevel | H to all | reliable, on change | `u32 buildingNetId` (or `u8 buildingType` + actor path), `i32 level`, `u8 byPlayer` |
| MapUnlocked | H to all | reliable, on change | `str mapName`, `u8 cameraType` (`EDecorationCameraType`), `u8 byPlayer` |
| FeatureUnlocked | H to all | reliable, on change | `str featureName` |
| DecorationVisibility | H to all | reliable, on change | `str mapName`, `u8 hidden` |
| UnlockTags | H to all | reliable, on change | `u16 count`, then per tag `str tag`, `u8 kind` (UI or gameplay), `u8 state` |
| PiecePlaced (later) | both | reliable | `u32 netId`, transform, `u32 snapPointNetId` |

Join-in-progress needs none of these while joining loads the host's save; they matter once a live join without a save exists.

**Side effect for other systems:** an upgrade streams in sublevels that can bring new shelves, pumps and registers. `k_shared_actor_classes` is registered once at session start, so after any `BuildingLevel` or `MapUnlocked` the host has to register new station actors and send them (entity snapshot delta).

## Randomness

No `KismetMathLibrary:Random*` or `RandomStream` call in any building, tech tree, decoration camera, placement, ruin or wall Blueprint in `bytecode/`. Native candidates to confirm:
- `RuinSpawner:TrySpawnRuin` (rubble respawn) *(hypothesis)*.
- `Ruins:SpawnTrash` (trash from digging) *(hypothesis)*.
- `BackMask:AwardDecoration(ChanceToGet, MaxAmount, MaxCategory, ...)`: decoration loot from car trunks (`customers.md`).
- `FCustomizationContractChancesBasket`: repaint contract rolls (DLC) *(hypothesis)*.

## Open questions / next traces

- [ ] **Trace: tech tree upgrade.** Save with money for the next gas station level. Open the PC, upgrades tab, select the next `TA_GasStation_0x` node, press level up, watch the cutscene to the end. Watch `BP_TechTreeManager_C:TryToUnlockTechnology`, `CheckUnlockCost`, `PayCost`, `UnlockCurrentTechnology`, `TechTreeManager:UnlockTechnology`, `InteractableActor:SetActorLevel` (with arguments), `UpdateMesh`, `LoadMaps`, `UnloadMaps`, `PerformUpgradeActions`, `ActionManagerSubsystem:HandleAction`, `GameplayStatics:LoadStreamLevel`, `UpgradeStationCamera:UnblockMap`, `GSSPlayerState:AddMoney` (sign of `money`). Read `CurrentActorLevel` before and after.
- [ ] **Trace: workshop or warehouse level up from its own PC tab**, if the button still exists: `P_PC_Workshop_C:PayForWorkshop` / `P_PC_Warehouse_C:PayForWarehouse`, same watch list.
- [ ] **Trace: buy a sector.** PC, decorations tab, pick a cheap unbought sector (`Camera_GS_Side_Sector` or a decoration), buy it. Watch every `PC_DecorationBase_WBP_C` event (to find the buy event), `AddMoney`, `RemoveFromPlayerInventories`, `DecorationCamera:LoadDecorationLevel`, `LoadStreamLevel`, `UnloadStreamLevel`, `OnMapUnlocked` listeners, `TrafficManagerSubsystem:UpdateCurrentTrafficImpact`. Read `UnlockedMaps` before and after.
- [ ] **Trace: hide and show an owned decoration** in the decoration management list: `DecorationManagementEntry_WBP_C`, `UnloadDecorationLevel`, `DecorationsHidden`.
- [ ] **Trace: load a save with upgrades** (main menu, continue): `SetActorLevel` with `bLoadedFromSaveGame = true`, which GameActions run, and whether `GSSGameState_BP_C` streams `UnlockedMaps`. This decides how a client should replay a level.
- [ ] **Trace: move a shelf and place a new decoration** (construction mode): `SpawnGhostInteractableActor`, `StartMovingActor`, `PlaceActor`, `CanBeSpawned`, `ClearHandleActor`, `OnMovableDecorationPlaced`, `OnPlaceableActorInitialized`.
- [ ] **Trace: buy an extra feature** (for example the automatic valve, if reachable): who calls `SetNewAdditionalFeature` and what fills `UnlockedFeatures`.
- [ ] **Probe:** call `SetActorLevel(level, true, true)` on a client with CoopProbe and compare its world with the host's (meshes, sublevels, path points, new shelves).
- [ ] Is the tech tree rebuilt from building levels every time the tab opens (`CheckTechnologyByBuildingsLevel`), or only once? If once, the client also needs `TechTreeManager:UnlockTechnology` replayed.
- [ ] Do upgrade sublevels spawn station actors (shelves, pumps, registers) that `EntityRegistry` must register mid-session?
- [ ] Which `UGameAction`s do upgrades carry (`UpgradeActions` in the `DA_*_DemoMapka` assets)? FModel can read them. Any `UAddMoneyGameAction` or `UAddGasStationFuelGameAction` there must run on the host only.
- [ ] Ruins: do sectors need rubble cleared first (`AInteractableBuilding:CanBeUnblocked`), and does digging need sync (maintenance doc)?

## Sources

- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`):
  - `GSS2.hpp`: `AInteractableActor`, `APlaceableActor`, `AInteractableBuilding`, `ACentralShop`, `ABuildArea`, `ABuildingBlueprint`, `ACameraUnlockBase`, `ADecorationCamera`, `AUpgradeStationCamera`, `ACustomizationHousePart`, `ARuins`, `ARuinSpawner`, `AGSSGameState`, `AGSSPlayerCharacter`, `AGSSWorldSettings`, `UDA_BuildingUpgrades`, `UDA_SpecificBuildingUpgrade`, `UFeatureUpgrade`, `UActionManagerSubsystem`, `UGameAction` and subclasses, `UGlobalEventSubsystem`, `UUpgradeBuildingObjective`, `UGSSGameInstance`, `UGSSSaveGame`, `UPC_Upgrades`; structs `FMapIndependentBuildingSublevels`, `FUpgradingMap`, `FUnblockMapStruct`, `FSavedGasStation`, `FSavedBaseInteractableBuilding`, `FUnlockableUIState`, `FUnlockableGameplayStuffState`
  - `TechTree.hpp`, `TechTree_enums.hpp`, `GSS2_enums.hpp`
  - BP headers: `BP_TechTreeManager.hpp`, `BP_AdvencedTechnologyAsset.hpp`, `WBP_UpgradesParent.hpp`, `WBP_TechTreeSlot.hpp`, `GasStationUpgrade.hpp`, `GarageUpgrade1.hpp`
- Bytecode (`bytecode/`): `BP_TechTreeManager_C`, `WBP_TestUpgradeTree_2_0_DemoMapka_C`, `WBP_TechTreeSlot_C`, `P_PC_Workshop_C`, `P_PC_Warehouse_C`, `PC_DecorationBase_WBP_C`, `DecorationCamera_BP_C`, `UpgradeDecorationCamera_BP_C`, `WBP_CampersStatus_C`, `Gas_Station_1_BP_C`, `Garage_BP_C`, `GSSGameState_BP_C`, `PlayerCharacter_BP_C`, `ToiletDoor_BP1_C`, `Ruins_Base_C`, `Digger_BP_C`
- Object dump: 58 `DecorationCamera_BP_C` and 5 `UpgradeDecorationCamera_BP_C` on the main map, the `TA_*` technology assets, the `DA_*_DemoMapka` upgrade assets, `BP_TechTreeManager_GEN_VARIABLE` on `PlayerCharacter_BP_C`
- Trace: `research/traces/2026-12-01_close-station-sign.log` (unlock-tag reads at 2.617)
- Related docs: `money.md`, `interaction.md`, `shop.md`, `customers.md`
