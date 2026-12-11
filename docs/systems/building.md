# Building, expansion and the tech tree

> **Status:** syncing (building levels, bought maps and their sublevels, placed shelves and decorations, hidden decorations, extra features, unlock tags; see "Implemented" below). Traced: a workshop restore through the tech tree and a save load from the menu. Decoration and camper buys go through the host (actions 70 and 71), from the bytecode only. Placement and extra features are still static, so their sync is a hypothesis until the tests below pass.
> **Sources:** `research/traces/2026-12-02_workshop-restore-upgrade.log` (14.282 tab open, 25.833-33.855 level up and cutscene), `research/traces/2026-12-02_continue-from-menu.log` (2.617-6.814), `2026-12-01_close-station-sign.log` (unlock-tag reads), dump build `research/dumps/build-22000268-full` (`GSS2.hpp`, `TechTree.hpp`, BP headers, `bytecode/`, `UE4SS_ObjectDump.txt`).
> **Needed by:** "Expansion purchases and area unlocks" (Up Next), and later building upgrades, placement and decorations on the "Station Building & Upgrades" list.

## Summary

The player grows the station in three ways. **Building upgrades** raise a building's level (gas station, workshop, warehouse, car wash, DLC buildings) from the PC upgrade tree. **Area and decoration unlocks** are bought on the PC "decorations" tab: a camera flies to a sector and buying it streams in a sublevel. **Placement** moves shelves and decorations in construction mode.
All three change the world for everyone, cost money and are saved, so in co-op the host must run every purchase and every client must replay the result.

Key findings:
- **A building upgrade ends in the native level change, `InteractableActor:SetActorLevel(Level, bLoadedFromSaveGame, bNewVersion)`.** In bytecode the tech tree (`BP_TechTreeManager_C:UnlockCurrentTechnology`) and the older PC tabs (`P_PC_Workshop_C:PayForWorkshop`, `P_PC_Warehouse_C:PayForWarehouse`) all end there. The per-level data (`FMapIndependentBuildingSublevels`) lists sublevels to load and unload, items to unlock, `UGameAction`s to run and a cutscene. So the visible change is mostly **level streaming** (`UnloadMaps`, `LoadMaps`, traced).
- **Traced: the workshop restore did not show `SetActorLevel` or `TechTreeManager:UnlockTechnology` as calls**, only their effects (`workshop-restore-upgrade.log` 25.833). A save load does show `SetActorLevel(Level=1, bLoadedFromSaveGame=True, bNewVersion=False)`. So nothing may depend on hooking `SetActorLevel` at upgrade time; the level poll is the detector, and the client replays by calling it, not by hooking it.
- **Traced: an upgrade streams in station actors mid-session.** The workshop's `Garage_lvl1` sublevel brought shelves, a car lift and a computer (25.900), and its new shelves stocked themselves (25.967).
- **An area unlock is a map name added to `AGSSGameState.UnlockedMaps`.** `PC_DecorationBase_WBP_C` pays, adds the name, fires `GSSGameState.OnMapUnlocked` and `GlobalEventSubsystem.OnDecoractionCameraBought` and `OnBuildingUpgraded`, then the camera calls `DecorationCamera:LoadDecorationLevel`, which runs `GameplayStatics:LoadStreamLevel`. 58 `DecorationCamera_BP_C` sectors exist on the main map.
- **The tech tree is not saved on its own** *(hypothesis)*. `UGSSSaveGame` has building levels (`FSavedGasStation`) and `UnlockedMaps`, but no technology list. `WBP_TechTreeSlot_C:CheckTechnologyByBuildingsLevel` calls `TechTreeManager:UnlockTechnology` from the current building levels, and the trace shows it running for all 30 slots when the upgrade tab is built (14.282), so the tree is rebuilt from levels each time the tab opens. The manager is a component on each player character (`AGSSPlayerCharacter.TechTreeManager`), so a client's tree follows its own world's building levels.
- **Purchases pay with `GSSPlayerState:AddMoney`** with a negative amount, not `SubtractMoney`. Traced: the workshop restore paid `AddMoney(DetailedYieldType=UPGRADES, Quantity=1, money=-400, bTrackEconomy=True)`, and the wallet went from 667.65 to 267.65. No autosave followed. The `MoneyShare` wallet watcher already catches it. But today a client that buys an upgrade pays the shared wallet while the upgrade happens only on its own machine.
- **Best detector:** poll `CurrentActorLevel` of every building in `AGSSGameState.Buildings` plus the length of `UnlockedMaps`, `UnlockedFeatures` and `DecorationsHidden`. Each is one int or array read, and the poll catches native writers. `GlobalEventSubsystem.OnBuildingUpgraded(BuildingType, NewBuildingLevel, bLoadedFromSave)` is the matching event if a delegate binding is preferred, but it fired twice for the one traced upgrade.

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
| `WBP_UpgradesParent_C : UPC_Upgrades`, `WBP_TestUpgradeTree_2_0_DemoMapka_C`, `WBP_TechTreeSlot_C` | BP widgets | The PC upgrade tab. The level-up button (`LevelUpButtonMain`) calls `TryToUnlockTechnology` (traced) |
| `WBP_PC_Home_Card_C` | BP widget | A building card on the PC home tab. `RestoreBuilding` only opens the upgrade tab (`MainPC:OpenTabByTabToCreate`); it buys nothing (traced) |
| `P_PC_Workshop_C`, `P_PC_Warehouse_C` | BP widgets | Older (or parallel) level-up buttons: `PayForWorkshop` / `PayForWarehouse` check `CanBePaid_Tag`, pay and call `SetActorLevel`. Data from `ST_UpgradeBuildings` rows. The traced workshop restore did not use them |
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
| `ACustomizationHousePart` (`Customization_Wall_BP_C`, `_Door_`, `_Window_`, `_Roof_`, `_Pillar_`) | native, BP | Walls and their paint and wallpaper (`SetWallColour`, `PaintingWall`, `ChangePaintType`). Listed in `AGSSGameState.CustomizationHouseParts`. Paint is synced by `WallPaintShare` (`maintenance.md`, "Implemented: wall paint") |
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
| `AGSSGameState.UnlockedFeatures` (0x8C8) | `TArray<FName>` | Owned extra features. The only row of `AdditionalUpgrades` is `Automatic_Valve` (AIRSTRIP DLC) | Save load (`GSSGameInstance:LoadAdditionalUpgrades`); no Blueprint writes it (see "Implemented: hidden decorations and extra features") |
| `AGSSGameState.DecorationsHidden` (0x908) | `TArray<FName>` | Owned decorations the player hid. A hidden one is not in `UnlockedMaps`; owned means in either list (`PC_DecorationBase_WBP_C:GetNextDecorationCamera`) | `DecorationCamera:UnloadDecorationLevel` adds, `DecorationCamera_BP_C:LoadDecorationLevel` removes (decoration management list) |
| `AGSSGameState.BoughtDecorationAmount` (0xA5C) | int32 | Count for achievements | decoration purchase |
| `AGSSGameState.CustomizationHouseParts` (0x800), `GasStationSections` (0x820), `GroundDecorationAreas` (0x830) | arrays | Walls, sections, build areas | map load |
| `UActionManagerSubsystem.UnlockableUIStates` (0x50), `UnlockableGameplayStuffStates` (0x60) | tag arrays | Which tabs, buttons and gameplay features are unlocked | tutorial and quest steps, upgrade actions |
| `UTechnologyTree.UnlockedTechnologies` (0x1C0) | map | Tech nodes shown as owned | `UnlockTechnology`; rebuilt from building levels when the upgrade tab opens (traced call, native write not seen) |
| `APlaceableActor.bConstructionMode` (0x401), `CurrentSnapPoint` (0x480), actor transform | bool, ptr | A piece being placed and where it ends up | `StartMovingActor`, `PlaceActor` |
| Save `UGSSSaveGame.SavedGasStation` (`GasStationLevel`, `GarageLevel`, `MagazineLevel`, `CarWashLevel`, `PartySpotLevel`, `PartyTimeLevel`, `RoofLevelName`) | ints, name | **Saved building levels** | `GSSGameInstance:SaveGasStation` |
| Save `UGSSSaveGame.UnlockedMaps`, `UnlockedFeatures`, `DecorationsHidden`, `MapsToUnload`, `BoughtDecorationAmount` | arrays | **Saved unlocks** | `SaveMaps`, `SaveAdditionalUprades`, `SaveDecorations` |
| Save `SavedUnlockableUITags`, `SavedUnlockableGameplayStuffTags`, `SavedWalls`, `SavedDecorations`, `SavedShelves`, `SavedRuin`, `SavedRuinSpawner` | arrays | Unlock tags, walls, placed pieces, rubble | `SaveActionManagerSubsystem`, `SaveDecorations`, ... |

Everything above is saved, and joining loads the host's save, so a joiner starts in step. Only changes made during a session need sync.

## Flow

The tech tree upgrade and the save load are traced; the rest is from bytecode.

### Building upgrade through the tech tree (traced)

From `workshop-restore-upgrade.log` (solo, save `AutoSave13`, day 9). The player restores the ruined workshop (`Garage_BP_5`) from the PC.

1. 14.282 `WBP_PC_Home_Card_C:RestoreBuilding` on the workshop card: `MainPC:OpenTabByTabToCreate`, `ChangeTab` to the upgrade tab. Each of the 30 `WBP_TechTreeSlot_C` runs `OnTechNodeInitialized`, `SetVizualAndInfo`, `CheckTechnologyByBuildingsLevel`. `P_PC_Workshop_C:PayForWorkshop` is never called.
2. 25.833 the `LevelUpButtonMain` click in `WBP_TestUpgradeTree_2_0_DemoMapka_C`, then `BP_TechTreeManager_C:TryToUnlockTechnology`, `CheckUnlockCost`, `TryPayTechnologyCost` (`GSSFunctionLibrary:IsDLCEnabled`), `PayCost`: `GSSPlayerState:AddMoney(UPGRADES, Quantity=1, money=-400, bTrackEconomy=True)`, money widgets, `QuestChallengeManager:StatUpdated`. No `AddContractPoints` or `RemoveFromPlayerInventories` for this node.
3. Same frame: `UnlockCurrentTechnology`, the tree widget's `OnTechnologyUnlockStateChanged`, `Garage_BP_C:UpdateMesh`, `AchievementManager:NativeHandleAchievement`, then the PC widget is destroyed (`WBP_MainPC_C:Destruct`). **`TechTreeManager:UnlockTechnology` and `SetActorLevel` do not appear.** The delegate and `UpdateMesh` sit deeper than their BP caller with unlogged frames between, which fits native calls the tracer did not report (its baseline filter muted 302 functions at start, unlisted).
4. 25.855 `InteractableActor:UnloadMaps` on the garage. 25.867 `DE_Garage1_C:InitializeEventDisplay` (Hide UI, `SetPreventCharacterMovement`, `WBP_SequenceSkip_C`) starts the `GarageUpgrade1` sequence. The cutscene is skippable and ends at 33.855 (`FinishEventDisplay`), about 8 s.
5. 25.900 the `Garage_lvl1` sublevel's actors run BeginPlay: garage shelves (`StandMirror_C`, `StandScratchFix_C`, `BigStandTire_C`), `CarLift_BP_C`, `Computer_C`, `B_FluorGarage_C` lights, and `GasStation_*` walls, doors and roof parts. `CarLift_BP_C` calls `InteractableBuilding:OpenCloseBuilding`, which reaches `ChunchumanchuSubsystem:OnBuildingUpgraded` and `UpgradeBuildingObjective:OnBuildingUpgraded`.
6. 25.917 and 25.967 `InteractableActor:LoadMaps`. Under the second: `GetActorLevel`, then for each new shelf `00_Stand_C:ReFillShelfes` (`InventoryComponent:IsEmpty` on `ItemInventory`, `Shelf:CheckItem`, `Shelf:AddProduct`), `Garage_BP_C:RefreshCarLiftRefs`, and `OnBuildingUpgraded` again (twice in all).
7. 25.967 the quest step `MainGame_Q_46_O_01_BuyGarage` finishes, unlock-tag listeners and `TrafficManagerSubsystem:OnNewGameplayStuffUnlockStateChanged` fire, and at 25.983 `MainGame_FuelPriceBoardObjective` starts.

Not seen: `GameplayStatics:LoadStreamLevel`, `UpgradeStationCamera:UnblockMap`, `PerformUpgradeActions`, `ActionManagerSubsystem:HandleAction`, and any save.

### Building upgrade, bytecode view

1. `WBP_TestUpgradeTree_2_0_DemoMapka_C` (the level-up button event in its ubergraph) calls `BP_TechTreeManager_C:TryToUnlockTechnology(Technology)`.
2. Ubergraph: `TechTreeManager:IsTechnologyUnlocked`, `TechTreeManager:HasUnlockedParents`, then `CheckUnlockCost` and `TryPayTechnologyCost` (`GSSFunctionLibrary:CanBePaid_Tag`, `IsDLCEnabled`, building level, required items, contract points).
3. `BP_TechTreeManager_C:PayCost`: `GSSPlayerState:AddMoney` (`Cost` times a factor), `GSSPlayerState:AddContractPoints` (`CostCP`), `GSSFunctionLibrary:RemoveFromPlayerInventories` (`RequiredItems`).
4. `BP_TechTreeManager_C:UnlockCurrentTechnology`: `TechTreeManager:UnlockTechnology`, achievement (`NativeHandleAchievement`), then **`SetActorLevel(BuildingLevel)` on the asset's `Building`**, then `OnTechnologyUnlock`.
5. Native `InteractableActor:SetActorLevel` *(hypothesis, from the fields and function names; the trace confirms `UpdateMesh`, `UnloadMaps`, the event display, `LoadMaps` and `OnBuildingUpgraded`)*: reads the level's `FMapIndependentBuildingSublevels`, streams `SubLevelsToLoad` / `SubLevelsToUnload` (`LoadMaps` / `UnloadMaps`), `UpdateMesh` (BP), `UnlockItems`, `PerformUpgradeActions`, `LoadAndPlayEventDisplay` (the upgrade cutscenes: the `GasStationUpgrade` and `GarageUpgrade1` level sequences), fires `OnActorLevelChange` and `GlobalEventSubsystem.OnBuildingUpgraded`. `AUpgradeStationCamera:UnblockMap` may run here too, for sector maps tied to the building.
6. Listeners: `UUpgradeBuildingObjective:OnBuildingUpgraded` (quests), tech-tree widgets (`OnTechnologyUnlockStateChanged`).

`P_PC_Workshop_C:PayForWorkshop` and `P_PC_Warehouse_C:PayForWarehouse` do steps 2-4 in one function (`CanBePaid_Tag`, `AddMoney`, `SetActorLevel(GetActorLevel + 1)`). No traced path reached them.

### Save load (traced)

From `continue-from-menu.log` (main menu, Continue, same save).

1. 2.617 `GSSGameInstance:InitLoadGame(USaveGame=AutoSave13_DM)`.
2. 6.213 `GSSGameInstance:LoadMaps` (every frame; muted after 3 calls). 6.329 each `UpgradeDecorationCamera_BP_C` gets `OnLoadGameProgressUpdated` and runs `UnblockMap` (`UpgradeStationCamera:GetMapToUpgrade`): 25 calls, then muted.
3. 6.814 per interactable: `InteractableActor:LoadGameBeginPlay`, `SetActorLevel(Level=1, bLoadedFromSaveGame=True, bNewVersion=False)`, `UpdateMesh`. The 30 logged calls are small interactables (homes, radios, computers, RV spots, `OpenGasStation_C`); the tracer then muted the call, so the main buildings' arguments were not captured. Their `LoadGameBeginPlay` and `UpdateMesh` did run (`Gas_Station_1_BP_C`, `Garage_BP_C`, `WareHouse_C`), as did `CarWash:StationUpgraded`.
4. Not seen: `OnBuildingUpgraded`, any event display, `DecorationCamera:LoadDecorationLevel`, and no GameAction except `SpawnObjectiveMarkerGameAction`. `GSSGameState_BP_C:OnLoaded` ran, but no streaming of `UnlockedMaps` was visible.

### Area or decoration unlock (PC decorations tab)

1. The player browses sectors; `PC_DecorationBase_WBP_C:Get Next Camera` moves the view (`CameraUnlockBase:ActivateCamera`, `SetViewTargetWithBlend`).
2. Buy: the click on `GSSButton_103` (`BndEvt__PC_DecorationBase_WBP_GSSButton_103_K2Node_ComponentBoundEvent_3_OnButtonClickedEvent__DelegateSignature`), or `GamePadBuyDecoration` from `OnKeyDown` on a gamepad. Both only enter `ExecuteUbergraph_PC_DecorationBase_WBP`. *(Hypothesis: `GSSButton_103` is the only button left once `REAL_BACK`, `REAL_NEXT` and `REAL_EXIT` (navigation) are taken out, and it has the two hover events that would play the `BuyHover` animation.)* The ubergraph then calls `GSSPlayerState:GetMoney`, `Check if Enough BPs`, `GSSPlayerState:AddMoney` (`UnblockMapStruct.Price`), `RemoveFromPlayerInventories` (blueprint items), `StatKeeper:AddValue`.
3. `Array_AddUnique` to `GSSGameState.UnlockedMaps`, broadcast `GSSGameState.OnMapUnlocked`, `GlobalEventSubsystem.OnDecoractionCameraBought`, `GlobalEventSubsystem.OnBuildingUpgraded`. `TrafficManagerSubsystem:UpdateCurrentTrafficImpact` (decorations raise traffic).
4. `DecorationCamera:LoadDecorationLevel(LevelName, UUID)` (BP `DecorationCamera_BP_C`): `GameplayStatics:LoadStreamLevel`, `LoadDependingMaps`, and `UnloadStreamLevel` for levels it replaces (`DecorationCamera:UnloadCollidingLevels`).
5. Listeners: `ToiletDoor_BP1_C:OnMapUnlocked_Event_0`, PC widgets.

What is bought is `CurrentDecorationCamera`'s next map: `DecorationCamera:GetNextDecorationMapToUnlock` returns `bIsMaxUpgraded`, `MinGasStationLvLToUnblock`, `RequiredDLCName`, `MapDisplayName` and `RequiredTag`. `MapDisplayName` is the map name, not a display text: `RefreshProgressRoad` compares it with each `DecorationMap.Name`. The price row is `GSSWorldSettings.DT_Cameras` keyed by the map name *(hypothesis: `WBP_CampersStatus_C:SetCurrentCamperPrice` looks up `CurrentMap` there, and `AchievementCheck` matches the table's row names against `UnlockedMaps`)*. `Check if Enough BPs` counts building blueprint items in the player's own `ItemInventory` and `AirplaneItemInventory`.

On load, `GSSGameState_BP_C`'s ubergraph streams every name in `UnlockedMaps` and unloads `MapsToUnload` *(hypothesis from the props it touches)*.

### Camper purchase (RV camp DLC, bytecode only)

1. `WBP_CampersStatus_C` shows one camper at a time: `CurrentMap` is its `FCamperStruct.EmployeeHomeLevelName`, `SetCurrentCamperPrice` reads `DT_Cameras[CurrentMap].Price`, and `WBP_CamperSlot_C` greys out slots below `RequiredCentralShopLevel`. The list is `GSSWorldSettings.CampersData` (`UCampersDataAsset.Campers`).
2. Buy: `BndEvt__BuyCamperButton_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature`, or `GamePadBuyCamper`. The ubergraph checks `GSSPlayerState:HasEnoughMoney` and `MinLevelToUnlock`, pays with `AddMoney`, adds `CurrentMap` to `UnlockedMaps`, streams the camper's levels (`LoadStreamLevel`, `HandleLoadingMaps`, `HandleUnloadingMaps`, touching `GSSGameState.MapsToUnload` and building `MapsToLoad` / `MapsToUnload`), plays `CamperStruct.LevelSequenceToPlay` (`FinishBuyingTrailer`, `SkipCutscene`) and starts a timer for `NewEmployeeEventClass`.

### Unlock tags (traced, passive)

`close-station-sign.log` 2.617: `TutorialVolume:OnOverlapBegin` sets a UI tag natively (no `SetUnlockable*` UFunction call), which fires `OnNewUnlockableUIStateSet` in `WBP_QuestHolder_C`, `TabWidget_C`, `GSS_PlayerOverlay_WBP_C`. Each one then calls `ActionManagerSubsystem:GetUnlockableUIState`. `OpenGasStation_C:CanBeInteractable` reads it every frame. Unlock tags are tutorial and quest gating; they belong with `quests.md`, but upgrade actions can set them too.

### Placement (construction mode)

Native and untraced. Static findings (`GSS2.hpp`, `bytecode/`, the object dump):

- **What can be placed.** `APlaceableActor` (`bConstructionMode` 0x401, `CompatibileAreas`, `ConstructType`, `SnappedToActor`, `CurrentSnapPoint` 0x480) is the base of every building, but the pieces players put down are **shelves** (`AShelf`, BP `00_Stand_C` and its 22 children such as `SmallStandFood_lvl1_C`, `BigStandSoftDrinks_lvl1_C`) and **movable decorations** (`ADecorationBase`, BP `Decoration_Base_C`, `Decoration_Base_Ground_C`, `Decoration_Base_Wall_C`, `Decoration_Clock_C`, `Decoration_Hanger_C`, `Decoration_DustBowlPainting_C`). Both are `AItem`s (`AItem.bIsGhost` 0x240, `SpawnEventFinished(AsGhost)`), so the decoration and shelf you buy in the PC shop (`AGSSGameState.Decorations` and `BuildingsShop`, `FProductShopStruct` soft item classes) is the actor class itself *(hypothesis: it is carried as an inventory item class and spawned when placed)*.
- **Ghost.** `AGSSPlayerCharacter:SpawnGhostInteractableActor(AInteractableActorClass)` makes the preview, which is the player's handle actor (`interaction.md`). `00_Stand_C` and `Decoration_Base_C` read and write `Item.bIsGhost` and call `PlaceableActor:EnableGhostMode`; their `CanBeSpawned(bCompatibile, OverlapedElements, Reason)` only colours the preview. `WBP_PlacingShelfs_C` and `WBP_PlacingDecorations_C` only show key hints.
- **Moving.** The hammer (`AHammer : AKeyItem`, tool wheel `HAMMER`) holds the piece in `AHammer.EditedActor` (0x3A0) between `InteractWithPlaceableActor` and `StopInteractingWithPlaceableActor`; `PlaceableActor:StartMovingActor` / `PlaceActor` are native and no Blueprint calls them. `PlayerCharacter_BP_C` drives the snap keys (`ChangeSnapGridValue`, `ChangeSnapRotationValue`, `ToggleSnappingToGrid`).
- **Events.** `GlobalEventSubsystem.OnMovableDecorationPlaced(Decoration)` / `OnMovableDecorationRemoved(Decoration)`, whose only listener in the dump is `TrafficManagerSubsystem:OnMovableDecorationPlaced` / `Removed` (decorations add traffic). `OnPlaceableActorInitialized` / `DeInitialized` probably keep `AGSSGameState.PlaceableActors` (0x5B0) *(hypothesis)*. All fired natively, so a UFunction hook would not see them.
- **Saving.** `GSSGameInstance:SaveShelves` writes `FSavedShelves` (`PathName`, `Actor` class, `Transform`, slots, restock settings) and `SaveDecorations` writes `FSavedDecorations` (`FSavedDefaultActor{Actor, Transform, PathtName, bIsLoaded, Tags}`, `SnapPointName`). On load `LoadShelves` / `LoadDecorations` spawn them in the persistent level with unstable `_2147xxxxxx` names (dump: `SmallStandFood_lvl1_C_2147480409`, `Decoration_Hanger_C_2147480462`). Some pieces are placed in levels instead and keep stable paths (`DemoMapka:PersistentLevel.Decoration_Clock_3`, `BigStandIceCreamlvl_2`, the `Garage_lvl1` shelves); the saved `PathName` probably lets the save move those *(hypothesis)*. Wall decorations snap to runtime `SnapPoint_Wall_C` actors (50 in the dump) by name.
- **Identity.** Level pieces: their path (`EntityKind::Path`). Save-spawned pieces: class plus position (`EntityKind::Placed`), which matches because a joiner loads a save the host makes at join time. Pieces placed during a session: a host-assigned id from the entity id space. A shelf keeps its one `EntityRegistry` id however often it moves, so `ShelfShare` stock stays on it.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| **Building watcher:** read `CurrentActorLevel` of each actor in `AGSSGameState.Buildings`, twice a second | poll | **Host:** the main detector. A level that rose goes out as `BuildingLevel`. Catches every caller, native or BP |
| **Unlock watcher:** `AGSSGameState.UnlockedMaps`, `DecorationsHidden`, `MapsToUnload` twice a second, `UnlockedFeatures` every 2 s | poll | **Host:** new names go out as `MapUnlocked`, the hidden list as `DecorationsHidden`, features through the field mirror (implemented) |
| `InteractableActor:SetActorLevel` | none at upgrade time | Did not fire as a hookable call in the traced upgrade (25.833). Fires on load. Don't use it as a detector or a hint |
| `BP_TechTreeManager_C:TryToUnlockTechnology` | pre | **Client:** block; send `UpgradeRequest(techAsset)`. The traced entry point for the level-up button |
| `BP_TechTreeManager_C:UnlockCurrentTechnology` or `InteractableActor:LoadMaps` | post | **Host:** optional instant hint for a level change (both traced); the poll stays the source of truth |
| `P_PC_Workshop_C:PayForWorkshop`, `P_PC_Warehouse_C:PayForWarehouse` | pre | **Client:** block; send `UpgradeRequest` by building type. Not reached from the PC home card |
| `PC_DecorationBase_WBP_C:BndEvt__PC_DecorationBase_WBP_GSSButton_103_K2Node_ComponentBoundEvent_3_OnButtonClickedEvent__DelegateSignature`, `PC_DecorationBase_WBP_C:GamePadBuyDecoration` | block | **Client:** skip and send action 70 with the camera's next map (implemented) |
| `WBP_CampersStatus_C:BndEvt__BuyCamperButton_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature`, `WBP_CampersStatus_C:GamePadBuyCamper` | block | **Client:** skip and send action 71 with `CurrentMap` (implemented) |
| `PlaceableActor:PlaceActor`, `StartMovingActor` | none | Native, called from native code; a hook would likely never fire. Placing is polled instead (below) |
| **Piece watcher:** every live `Shelf` and `DecorationBase`, twice a second | poll | **Both:** new, moved and gone pieces. A piece is skipped while `bIsGhost` or `bConstructionMode` is set or while it is the local player's handle actor or the hammer's `EditedActor` |
| `ActionManagerSubsystem.UnlockableGameplayStuffStates`, `UnlockableUIStates`, once a second | poll | **Host:** `UnlockTags` (implemented, below). Polled, since some tags are set natively without a setter call |
| `UpgradeBuildingObjective:OnBuildingUpgraded` | none | Don't use as the detector: it only exists while that quest step is active |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Can this upgrade or unlock be bought (money, contract points, blueprint items, building level, DLC, tag) | **host** re-runs the game's own check (`CheckUnlockCost`, `CanBePaid_Tag`) | Show the button from mirrored state; send a request |
| Paying | **host** (its wallet is the shared one, `money.md`) | Never pay locally; the wallet arrives as `MoneyState` |
| Building level | **host** runs the real upgrade | Apply `BuildingLevel`: call `InteractableActor:SetActorLevel` under a guard. Load passes `bLoadedFromSaveGame=True, bNewVersion=False` (traced); whether that also streams the sublevels mid-session is the probe below |
| One-shot upgrade side effects (mails, notifications, money or fuel GameActions, achievements, quest progress) | **host** | Must not run them twice. The traced load fired no `OnBuildingUpgraded` and no event display, so a replay with `bLoadedFromSaveGame = true` likely skips quests and the cutscene; which GameActions run is still open |
| New shelves stocked by `ReFillShelfes` after an upgrade | **host** | Take the shelf contents from the host (`shop.md`), not from a local refill |
| Sector or decoration unlock | **host** | Add the name to `UnlockedMaps`, call `DecorationCamera:LoadDecorationLevel` on the matching camera (or `GameplayStatics:LoadStreamLevel` directly), broadcast `OnMapUnlocked` locally |
| Tech tree display | derived from building levels | Nothing extra: every slot runs `CheckTechnologyByBuildingsLevel` when the tab opens (traced) |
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
| FeatureUnlocked | H to all | reliable, on change | Done as a field mirror row instead (below) |
| DecorationsHidden (123) | H to all | reliable, on change | The whole sorted list (below) |
| UnlockTags | H to all | reliable, on change | `u16 count`, then per tag `str tag`, `u8 kind` (UI or gameplay), `u8 state` |

Join-in-progress needs none of these while joining loads the host's save; they matter once a live join without a save exists.

**Side effect for other systems:** an upgrade streams in sublevels that bring new station actors (traced: the workshop's `Garage_lvl1` brought shelves, a car lift and a computer). The host rescans `k_shared_actor_classes` every 2 s and broadcasts new ones as `EntityBind`. A client only matches them once it has streamed the same sublevel; with building sync on it streams it too, so they resolve. The car lift (`CarLift`) and computer (`Computer`) are shared classes since protocol 28.

### Implemented: building levels and bought maps (protocol 28, `game/building/`, `core/sync/BuildingSync`)

Wire formats are in `docs/protocol.md` ("Building"). Off with `ShareBuilding=off`.

- **Tech tree, client (`BuildingShare`):** a block hook on `BP_TechTreeManager_C:TryToUnlockTechnology` skips the client's own purchase and sends action 10 with the technology asset's path. Nothing is paid or built on the client.
- **Tech tree, host:** the handler loads the asset (only `/Game/` paths of class `BP_AdvencedTechnologyAsset_C`), finds its building (the `Building` soft pointer, else by short name in `AGSSGameState.Buildings`) and checks that the node is exactly one level above it. It then calls the game's `BP_TechTreeManager_C:CheckUnlockCost(Technology, WithoutPay=false)` on its own manager, which checks the conditions and pays from the host's wallet. If `CanUnlock` comes back true, it calls `SetActorLevel(level, false, false)`. The native `TechTreeManager:UnlockTechnology` is not called: the tree is rebuilt from building levels when the tab opens, and calling it on another player's tree risks a null tree.
- **Building levels (`Buildings`, host poll):** twice a second the host reads `CurrentActorLevel` of every building in `AGSSGameState.Buildings`, registers each as an entity and sends `BuildingLevel` with `upgrade = 1` when one rose, whoever caused it. A joiner gets every level with `upgrade = 0`.
- **Building levels, client:** a level exactly one above the client's own, sent as an upgrade, runs `SetActorLevel(level, false, false)`, the live upgrade path with its cutscene. Anything else (a joiner, a jump of more than one) runs `SetActorLevel(level, true, false)`, the save-load path. A client level above the host's is left alone and logged once.
- **Closing the PC (client):** in single player a purchase closes the PC in the same frame (`OnTechnologyUnlockStateChanged` calls `GSS_NewHud:DestroyGSSWidget` on `WBP_MainPC`), so the cutscene shows. The client skips that purchase, so when the host accepts action 10 the client closes the PC itself (`Buildings::close_pc_screen`, the `WBP_MainPC_C` in the HUD's `FocusedWidgets`). Before this, a client saw the upgrade only after leaving the PC, and could click the node again (the host refused it, 2026-12-03).
- **Decorations and campers, client (`BuildingBuy.cpp`):** block hooks on the decoration screen's buy button and gamepad buy, and on the camper screen's. The client works out what the click would buy (the camera's next map, or the camper screen's `CurrentMap`) and checks it the way the host will (`core/sync/MapPurchase`: not owned, the camera's next map or a listed camper, tag and DLC, gas station level, no blueprint items, the money). Only when that passes does it skip the click and send action 70 (decoration) or 71 (camper) with the map name. Anything else is left to the client's game, which shows its own message, or buys it and reports it as action 12. A second click while a request is out is skipped too, for 15 s or until the answer comes.
- **Decorations and campers, host:** the handler reads the same offer from its own world, checks it against its wallet and gas station level, pays with `GSSPlayerState:AddMoney(DECORATIONS or RVCAMP, money = -price, bTrackEconomy = true)` and unlocks the map like action 12 (`UnlockedMaps`, `LoadDecorationLevel` and `UnloadCollidingLevels`, or the sublevel for a camper; toilet doors, traffic). If the unlock fails after paying, the money goes back. A map someone already bought is denied, so two players buying the same thing at once pay once. The client gets the map back as `MapUnlocked` and redraws its open decoration and camper screens (`UpdateDescription`, `Refresh Section Counter`, `RefreshProgressRoad`, `WBP_CampersStatus_C:Refresh`).
- **Refusals (client):** a denied action 10, 11, 12, 70 or 71 carries one reason byte in the `ActionResult` data (`core/sync/PurchaseRefusal`: money, already bought, not the next one, locked, gas station level, building level, quest, items, contract points, or other). The host takes it from `check_buy` for 70 and 71, from the `CheckUnlockCost` conditions (or the node's level against the building's) for 10, and "already bought" for 11 and 12. The client turns it into a short message ("Not enough money.") and shows it with the game's own alert, `GSSBaseWidget:ShowMessageOnScreen(ToShow, Duration = 4)`, on the open PC's `CurrentTab` (else `WBP_MainPC` itself), the same call the decoration, camper and tech tree screens use for their own "not enough" messages. The native creates the alert from `GSSDeveloperSettings.AlertWidgetClass` (`AllertMessage_C:SetAlertValues`; traced from `PC_OrderList_WBP_C` and `WBP_ScheduleEmployee_C`). If the PC is closed by then (a 10 s timeout, say) it becomes a mod toast. Logged as `the host did not apply <what> (status S, reason R); told the player "<text>" on the PC screen` (or `in a toast`).
- **Not run for a host-side buy** *(same as action 12)*: `StatKeeper:AddValue`, `OnDecoractionCameraBought` and `OnBuildingUpgraded` broadcasts, `AchievementCheck`, the camper cutscene and its new-resident event.
- **Purchase screens without a hook:** the older PC tabs (`PayForWorkshop`, `PayForWarehouse`, which no traced screen reached), decorations that need blueprint items (the items are in the buyer's own inventory, and the item class is a literal in the bytecode), and any click the client can't resolve (no camera, no price row, no sublevel). On a client they still run in its own game and pay once through the shared wallet (`MoneyShare` sends the delta). The client then notices the new level or the new `UnlockedMaps` name and reports it as action 11 or 12, and the host applies the same result without paying again. A purchase the host already has is denied and logged as possibly paid twice. Maps that turn up in the client's `UnlockedMaps` within 5 s of it taking a host level by upgrading (a building's addon, such as `Garage_lvl1_Addon`) came with that upgrade, as on the host, and are not reported (`map ... came with the host's building upgrade; not reported`). In the 2026-12-04 test that report was the only cause of the "paid twice" warning: the host paid 400 once, and the client's `SubtractMoney(400)` was the money sync taking the host's balance.
- **Maps (`MapUnlocks`):** the host polls `UnlockedMaps` and broadcasts each new name as `MapUnlocked`. A joiner gets the whole list. A client adds the name to its own `UnlockedMaps` (export text and import), calls `LoadDecorationLevel` on the decoration camera with that map, and fires `ToiletDoor_BP1_C:OnMapUnlocked_Event_0` on every toilet door. For action 12 the host does the same plus `UnloadCollidingLevels` and `TrafficManagerSubsystem:UpdateCurrentTrafficImpact`.
- **Sublevels (`LevelStreams`):** the host follows only the purchase sublevels: `UnlockedMaps`, `MapsToUnload`, every building's `MapsToLoad` / `MapsToUnload`, and the upgrade cameras' `UpgradingMaps`. For 30 s after any purchase it sends a `LevelState` whenever one of them changes `bShouldBeLoaded` / `bShouldBeVisible`. A joiner gets the current state of all of them. Outside that window changes are not sent, because the decoration preview camera also streams sublevels in and out. The client calls `SetShouldBeLoaded` / `SetShouldBeVisible` on its own `LevelStreamingDynamic` of the same short package name, and only when its state differs.
- **Entities:** the sublevels bring station actors with them, so `CarLift` and `Computer` are now shared classes, next to the shelves the 2 s rescan already found.

Hypotheses this rests on (each is an open question below):
- `CheckUnlockCost` with `WithoutPay = false` pays the way the button does *(hypothesis from bytecode; the trace showed only the `AddMoney`)*.
- `SetActorLevel(level, false, false)` on a client plays the same upgrade as the button, and `(level, true, false)` mid-session streams the right sublevels *(hypothesis)*.
- The upgrade data assets carry no money or fuel `GameAction`s, so a client replay can't pay or add twice. The object dump holds no `AddMoneyGameAction` or `AddGasStationFuelGameAction` instance, and `DA_Cinema` only has `LockUnlockGameplayStuf` *(checked in the dump, not in game)*.

### Implemented: placing shelves and decorations (protocol 31, `game/building/PlacementShare`, `core/sync/PlacementSync`)

Off with `ShareBuilding=off`. Trash bins are included since the second version. Wire formats are below until `docs/protocol.md` has them.

- **Watcher (`Placements`, both sides):** twice a second every live `Shelf`, `DecorationBase` and `TrashBin` (the three kinds the save keeps with a transform) is read: class, location, rotation, whether it came with a level (`RF_WasLoaded`) and whether it sits in the persistent level. A piece is settled unless it is the local player's handle actor, the hammer's `EditedActor`, or it moved since the last scan. So only where it is put down syncs. `bIsGhost` and `bConstructionMode` are only logged: the first test (2026-12-04, logs `gsscoop-host-20261204-030748.log`, `gsscoop-client-20261204-030801.log`) found all 6 of the host's pieces with one of them set, so nothing synced.
- **Diagnostics:** the first scan logs the counts by class and, for the first 8 pieces, place, level, settled or busy and both flags. Every change of what the local player holds or edits (a placeable only) is logged with its class and flags.
- **Host:** the first scan names every piece through `EntityRegistry::add` (shelves keep the id `ShelfShare` uses). Later, a new run-time piece within 25 m of the host's player is broadcast as `PieceSpawn`; a new level piece (a streamed-in upgrade) is only named. A named piece standing somewhere new goes out as `PieceMove`, and the registry's position for it is updated so joiners still match it. A piece that disappears goes out as `PieceGone` if it was spawned at run time or lives in the persistent level; otherwise its level unloaded and nothing is sent. 
- **Client placing:** a run-time piece with no host id that stays settled for 1 s within 25 m of the player goes to the host as action 130 with a token. The host spawns the same class at that transform, names it, tells its traffic manager about a decoration (`OnMovableDecorationPlaced`), and broadcasts `PieceSpawn` with the token, which the client uses to name its own piece instead of spawning a second one. A repeat request for the same class within 5 cm gets the existing piece.
- **Client moving and removing:** a named piece put down elsewhere is action 131 (put back if the host refuses); a named run-time or persistent-level piece that disappears is action 132, and the host destroys its copy (traffic manager told first) and sends `PieceGone`.
- **Client applying:** `PieceSpawn` without a token is paired on the next scan, first through the entity registry, then with an unnamed piece of the same class within 50 cm, else spawned (never for a level piece); a paired piece is snapped to the host's transform. `PieceMove` teleports the piece unless this player is holding it. `PieceGone` destroys it. Pairings are kept in the entity registry (`bind_local`), so stock on a new shelf follows `ShelfShare`.
- **Joiners:** after the entity snapshot the host sends every named piece as `PieceSpawn` and then `PiecesSynced`. The client pairs them; pieces of its own the host didn't name are left alone and never reported.

| Message / action | Dir | Fields |
|---|---|---|
| 240 PieceSpawn | H to C | `u32 id`, `str class`, `vec3 pos`, `rot3 rot`, `u32 token` (answers action 130, else 0), `bool fromLevel` |
| 241 PieceMove | H to C | `u32 id`, `vec3 pos`, `rot3 rot` |
| 242 PieceGone | H to C | `u32 id` |
| 243 PiecesSynced | H to C | `u32 count` |
| action 130 PlacePiece | C to H | args `u32 token` (not 0), `str class` (content path, a `Shelf` or `DecorationBase` child), `vec3 pos`, `rot3 rot` |
| action 131 MovePiece | C to H | entity: the piece; args `vec3 pos`, `rot3 rot` |
| action 132 RemovePiece | C to H | entity: the piece; refused for a piece that came with a sublevel |

Not done or unverified:
- That the preview is the player's handle actor (and the moved piece the hammer's `EditedActor`) is from headers only. If it isn't, a preview that stays still for a second is placed on the host early and then moved or replaced; the `the player holding ...` lines show what the hand really holds.
- A host-side copy is only teleported: `SnappedToActor`, `CurrentSnapPoint` and wall snap points are not set, and `GlobalEventSubsystem` events, quests and achievements don't fire for it.
- Whether a spawned copy is saved by `SaveShelves` / `SaveDecorations` like a placed one.
- A piece taken from a sublevel shelf (not persistent) is not removed for others.
- The 25 m reach and 1 s settle times are guesses.

### Implemented: hidden decorations and extra features (protocol 37, `game/building/BuildingDecorations.cpp`, `Decorations`, `core/sync/DecorationSync`)

On with `ShareBuilding=on`.

**What the game does** (bytecode and exe, not traced):
- The decoration management list (`DecorationManagementEntry_WBP_C`, inside the PC decorations screen) has a checkbox per owned decoration. Hiding calls `DecorationCamera:UnloadDecorationLevel(LevelName, 2)`. That native unloads the level (and the camera's depending maps or event level), adds the name to `DecorationsHidden` and removes it from `UnlockedMaps` (exe: `AddUnique` on 0x908, `Remove` on 0x8A0). Showing calls `LoadDecorationLevel(LevelName, 0)` (BP, `DecorationCamera_BP_C`), which removes the name and its depending maps from `DecorationsHidden`, adds them back to `UnlockedMaps` and streams them in, then `ShowAllActorsOnSameSpotLandmarks(false)` and `UnloadCollidingLevels()`. The list then redraws with `DecorationManagementContainer_WBP_C:RefreshDecorationManagementTab`.
- `UnlockedFeatures` has one possible row, `Automatic_Valve` (`/Game/Assets/AirportTests/AdditionalUpgrades`, AIRSTRIP DLC). No Blueprint in the dump writes it, and `InteractableActor:SetNewAdditionalFeature` is a Blueprint event (in the object dump its function pointer is the script one, the same as `Actor:ReceiveBeginPlay`) that no Blueprint implements or calls. It is read through `GSSGameState:CheckIfFeatureOwned(Automatic_Valve)` by `GoToFuelMagazine_C` (the tanker driver's task: with the valve owned, no player has to turn the wheel) and `FuelWheel_C:SimpleInteraction` (owned: the wheel does nothing). So it only changes through the save or a mod, and nothing caches it.

**Hidden decorations:**
- **Host:** twice a second reads `DecorationsHidden` (sorted) and sends the whole list as `DecorationsHidden` (123) when it changes; a joiner gets it before the `MapUnlocked` list, and hidden names are left out of that list. Hidden names count as owned: they are added to the sent-map set (so showing one again is not a purchase), `MapOffer.owned` and action 12 treat them as bought.
- **Client following:** for each difference with the host's list it makes the list's own calls on the decoration camera that has the map (`UnloadDecorationLevel`, or `LoadDecorationLevel` plus the two calls after it), then redraws an open management list and decoration screens. The 30 s sublevel window also opens on the host, so `LevelState` follows as before.
- **Client toggling:** the client's own game hides or shows it first. The client sees the change in its next read and sends action 72 (`str map`, `u8 hidden`). The host checks the map is owned, makes the same calls and redraws its list; the new list then reaches everyone. Accepted: the client counts it in the host's list. Refused or timed out: the client puts its game back like the host's. A toggle being asked for is not put back by an older host list. Names in either list are marked known for the map follower, so showing one again is not reported as action 12.

**Extra features:** a field mirror row (index 5, `GSSGameState.UnlockedFeatures`, every 2 s, gate `ShareBuilding`). The client's own changes are put back by the mirror's recheck.

**Logs** (`[GSSCoop/building]`): host `decoration <map> was hidden here; sent to everyone` (or `shown`), `player N hid decoration <map>; hidden here too`, `player N showed decoration <map>; it already is here`, `player N hid decoration <map> in its own game, but it isn't bought here`, and `sent player N ... M hidden decorations ...` on join. Client `this player hid decoration <map>; asking the host`, `the host has decoration <map> hidden too`, `the host did not take decoration <map> as hidden (status S); putting it back like the host's`, `decoration <map> hidden like the host's` (or `shown`), and once `decoration <map> is hidden on the host, but no decoration camera here has it`. Features (`[GSSCoop/mirror]`): `sending unlocked features to clients` / `copying unlocked features from the host`, then once `unlocked features: applied the host's values; ...`.

Not done or unverified:
- Nothing is traced. That the client's `UnloadDecorationLevel` and `LoadDecorationLevel` calls hide and show exactly what the list does, and that `RefreshDecorationManagementTab` with default arguments redraws the list, are from bytecode.
- `UnloadCollidingLevels` may hide other decorations on the same spot; both machines run it, so their lists should agree, but that is untested.
- A feature's `LevelToLoad` sublevel is not streamed on a client: no game path buys one mid-session.

### Implemented: unlock tags (`game/quests/UnlockShare`, `UnlockTags`, `core/sync/UnlockSync`)

`UnlockTags` (217, host to all): two lists of `{str tag, u8 state}`, gameplay tags (`EUnlockableGameplayStuffState`: 0 locked, 1 unlocked) and UI tags (`EUnlockableUIState`: 0 hidden, 1 locked, 2 unlocked), each sorted, at most 255. Always on, like the quests that set most of them.

- **Why:** a client loads the host's save on joining, so it starts with the host's tags, but anything the host unlocked later (a quest step, the Host tools) never reached it. The car wash station, its lever and so its pistol check `IsGameplayStuffUnlocked` in `CanBeInteractable` and `DisplayInteractionInfo` (`CarWashStation_BP_C`, `CarWashLever_BP_C`), and the PC Employees tab checks its UI tag.
- **Host:** once a second reads both arrays of its `ActionManagerSubsystem` (layout checked at session start: 0xC per entry, `Tag` FName at 0, `State` at 8), and broadcasts them when anything changed. Joiners get them once. `UI.RedDots.*` tags stay per machine (they mark what this player hasn't looked at).
- **Client:** sets every host tag its own game lacks or has in another state with the game's setters, `SetUnlockableGameplayStuffState` and `SetUnlockableUIPartState`, so the HUD and stations listening to `OnNewGameplayStuffUnlockStateChanged` / `OnNewUnlockableUIStateSet` hear it. Tags only the client has are left alone. It applies a list once when it arrives, then reads back and warns if any still differ.
- **Host tools:** raising a building with the Upgrades row also unlocks the tags that building gets (`core/tools/UnlockPresets`: `Upgrades.<Building>.1..N` up to the levels the game has, plus `CarWash` and `Highlight.CarWashTrash` for the car wash, `CarLifts` and the car parts tab for the garage, the Employees tab for the caravan). The Unlocks rows "Unlock car wash", "Unlock garage" (its tags, and the workshop built to level 1 if it is still the ruin), "Unlock employees (PC tab and hiring)" (the tab, `Upgrades.EmpolyeeCaraven.1`, and the first camper in `CampersData` if none is owned, since hiring in `PC_Employe_C` needs a `Caravan` to house the worker) and "Unlock all features" set them on the host; clients follow through the sync.
- **Logs** (`[GSSCoop/unlocks]`): host `sent N gameplay and M UI unlock tags`, `unlock tags changed here (N gameplay, M UI); sent to everyone` with one `host: <tag> is unlocked` line per tag; `sent player P the N gameplay and M UI unlock tags`; client `set N gameplay and M UI unlock tags like the host's` with `now <tag> is unlocked` lines, or `the host's N gameplay and M UI unlock tags match this game's`; `K unlock tags still differ from the host's after setting them` if a setter didn't take.

Evidence: Joel's 2026-12-04 test save (`AutoSave15_DM.sav`) has `UnlockableGameplayStuff.CarWash`, `Upgrades.CarWash.1` / `.2`, `Upgrades.EmpolyeeCaraven.1` and `UI.UnlockableWidgets.Tabs.Employees` all LOCKED, and the car wash was built that session with the Host tools level row, which set no tags. So the pistol couldn't be picked up on either machine.

Hypotheses for the next test:
- The car wash station checks `UnlockableGameplayStuff.CarWash` (the literal isn't in the bytecode list; it's the only car wash gameplay tag in the saves besides the upgrade and highlight tags, which the row sets too).
- The setters add a tag the array doesn't have yet.
- `Upgrades.<Building>.N` gates buying level N in the tech tree, so setting it for levels the building already has does no harm.

## Randomness

No `KismetMathLibrary:Random*` or `RandomStream` call in any building, tech tree, decoration camera, placement, ruin or wall Blueprint in `bytecode/`. Native candidates to confirm:
- `RuinSpawner:TrySpawnRuin` (rubble respawn) *(hypothesis)*.
- `Ruins:SpawnTrash` (trash from digging) *(hypothesis)*.
- `BackMask:AwardDecoration(ChanceToGet, MaxAmount, MaxCategory, ...)`: decoration loot from car trunks (`customers.md`).
- `FCustomizationContractChancesBasket`: repaint contract rolls (DLC) *(hypothesis)*.

## Open questions / next traces

- [x] **Trace: tech tree upgrade.** Done with the workshop restore (`workshop-restore-upgrade.log`, see Flow). `AddMoney` is negative; `SetActorLevel` and `TechTreeManager:UnlockTechnology` did not show. `CurrentActorLevel` was not read before and after.
- [x] **Trace: workshop level up from its own PC tab.** The home card's Restore opens the tech tree; `PayForWorkshop` was not used. Whether any UI still reaches `P_PC_Warehouse_C:PayForWarehouse` is unknown.
- [ ] **Trace: buy a sector.** PC, decorations tab, pick a cheap unbought sector (`Camera_GS_Side_Sector` or a decoration), buy it. Watch every `PC_DecorationBase_WBP_C` event (to find the buy event), `AddMoney`, `RemoveFromPlayerInventories`, `DecorationCamera:LoadDecorationLevel`, `LoadStreamLevel`, `UnloadStreamLevel`, `OnMapUnlocked` listeners, `TrafficManagerSubsystem:UpdateCurrentTrafficImpact`. Read `UnlockedMaps` before and after.
- [ ] **Trace: hide and show an owned decoration** in the decoration management list: `DecorationManagementEntry_WBP_C`, `UnloadDecorationLevel`, `LoadDecorationLevel`, `DecorationsHidden`. The calls are known from bytecode (see "Implemented: hidden decorations"); the trace would confirm them.
- [ ] **Two-player test of hidden decorations** (needs a save with an owned decoration).
  - Host hides one on its PC (decorations, management list). Host: `decoration <map> was hidden here; sent to everyone`. Client: `decoration <map> hidden like the host's`; it disappears there and the client's open list shows it unchecked.
  - Client shows it again. Client: `this player showed decoration <map>; asking the host`, then `the host has decoration <map> shown too`. Host: `player N showed decoration <map>; shown here too`. It shows on both. No `this game bought map ... by itself` line on the client.
  - Late join with a decoration hidden since the last save. Client gets it hidden (`sent player N ... 1 hidden decorations ...` on the host), not shown and hidden again.
- [x] **Trace: load a save with upgrades, part one** (`continue-from-menu.log`). `SetActorLevel(Level=1, bLoadedFromSaveGame=True, bNewVersion=False)` per interactable, after `LoadGameBeginPlay`; `UpgradeDecorationCamera_BP_C:UnblockMap` per camera; no `OnBuildingUpgraded` or cutscene.
- [ ] **Load, still open:** the arguments for the main buildings (muted after 30 calls; retrace with `SetActorLevel` exempt from the mute), which GameActions run, and whether `GSSGameState_BP_C` streams `UnlockedMaps`.
- [ ] **Trace: move a shelf and place a new decoration** (construction mode), file `research/traces/YYYY-MM-DD_place-move-store-decoration.log`. GSSTracer `[Params] Functions`: `GSSPlayerCharacter:SpawnGhostInteractableActor`, `GSSPlayerCharacter:SpawnInteractableActor`, `GSSPlayerCharacter:ClearHandleActor`, `PlaceableActor:StartMovingActor`, `PlaceableActor:PlaceActor`, `PlaceableActor:EnableGhostMode`, `PlaceableActor:CanBeSpawned`, `Hammer:InteractWithPlaceableActor`, `Hammer:StopInteractingWithPlaceableActor`, `Item:SpawnEventFinished`, `TrafficManagerSubsystem:OnMovableDecorationPlaced`, `TrafficManagerSubsystem:OnMovableDecorationRemoved`. Steps, a few seconds apart with times noted: (1) open the inventory and take out a decoration bought earlier, walk around with the preview, rotate it once, put it down; (2) take the hammer, pick up that decoration, move it 2 m, put it down; (3) with the hammer, move a shop shelf and put it down; (4) store or remove the decoration (whatever the hammer offers); (5) save with F5. Answers: is the preview the same actor that gets placed (ghost to real) or a new spawn, which of the polled flags are set while placing, whether `PlaceActor` shows up at all, and how storing works.
- [x] **Buy an extra feature:** no screen does. The only row is the AIRSTRIP automatic valve, and `SetNewAdditionalFeature` is an unimplemented Blueprint event with no caller. `UnlockedFeatures` is mirrored anyway.
- [ ] **Probe:** call `SetActorLevel(level, true, true)` on a client with CoopProbe and compare its world with the host's (meshes, sublevels, path points, new shelves).
- [x] Is the tech tree rebuilt from building levels every time the tab opens? Yes: all 30 slots run `OnTechNodeInitialized`, `SetVizualAndInfo`, `CheckTechnologyByBuildingsLevel` when the tab is built (14.282), and the tab is destroyed with the PC. No `UnlockTechnology` replay needed.
- [x] Do upgrade sublevels spawn station actors that `EntityRegistry` must register mid-session? Yes: `Garage_lvl1` brought 5 shelves, a car lift and a computer (25.900). The host's 2 s rescan registers them.
- [ ] Which `UGameAction`s do upgrades carry (`UpgradeActions` in the `DA_*_DemoMapka` assets)? FModel can read them. Any `UAddMoneyGameAction` or `UAddGasStationFuelGameAction` there must run on the host only.
- [ ] **Two-player test of protocol 28** (`ShareBuilding=on`). The mod logs these under the `building` system.
  - Host buys a tech tree level. Host: `<building> is now level N; sent to everyone`. Client: `<building> is now level N like the host's (upgraded)`, the cutscene plays and the new sublevel shows.
  - Client buys a tech tree level. Client: `asked the host to buy tech tree node <TA_...>; nothing is paid or built here`, then `the host applied tech tree node ...`. Host: `player N bought tech tree node <TA_...> through the host: <building> is now level N`. Wallet drops once by the price.
  - Client buys a decoration sector. Client: `this game bought map <name> by itself; sending it to the host`. Host: `player N bought map <name> in its own game; bought here too (loaded by its decoration camera)`.
  - Late join after an unsaved host upgrade. Host: `sent player N K building levels, M bought maps and S sublevel states`. Client: `... is now level N like the host's (loaded like a save)`.
- [ ] **Trace: `CheckUnlockCost` from C++.** On the host, with CoopProbe or GSSTracer, have a client buy a node and watch `BP_TechTreeManager_C:TryPayTechnologyCost`, `PayCost`, `GSSPlayerState:AddMoney`, `InventoryComponent:RemoveFromPlayerInventories` and `SetActorLevel`. Pass: one `AddMoney` with the node's negative price, then the level change.
- [ ] **Trace: `SetActorLevel` replay on a client.** Steps: the host buys a workshop level while the client watches the workshop. Watch on the client `InteractableActor:LoadMaps`, `UnloadMaps`, `GameplayStatics:LoadStreamLevel`, any `GameAction` `Execute`, `GlobalEventSubsystem` `OnBuildingUpgraded`, and the cutscene. Pass: one cutscene, the `Garage_lvl1` shelves, lift and computer appear, and the client's `AddMoney` is not called.
- [ ] **Trace: `UnloadCollidingLevels`.** Used on the host for a client's sector. Watch `LoadStreamLevel` / `UnloadStreamLevel` after it and compare `MapsToUnload` with a sector the host bought itself.
- [x] **Find the decoration and camper buy events.** From the bytecode: `GSSButton_103`'s click and `GamePadBuyDecoration`, and `BuyCamperButton`'s click and `GamePadBuyCamper`. Not traced.
- [ ] **Two-player test of actions 70 and 71.**
  - Client buys a decoration sector it can afford. Client: `asked the host to buy decoration <map> for <price>; nothing is paid or unlocked here`, then `the host applied decoration <map>` and `map <map> bought like the host's (loaded by its decoration camera)`. Host: `player N bought decoration <map> through the host for <price>`. The wallet drops once; the sector shows on both. No `this game bought map ... by itself` line on the client.
  - Both players buy the same sector at the same moment (client on the PC, host on its own PC). Host: either its own purchase and `player N asked to buy decoration <map>, but it is already bought`, or the client's purchase first. The wallet drops once.
  - Client clicks buy without enough money. Client: `decoration <map>: there isn't enough money; this game handles the click itself`, and the game's own message shows.
  - Client buys a camper (RV camp DLC). Client: `asked the host to buy camper <map> ...`. Host: `player N bought camper <map> through the host`. Check the camper appears for both, and note what is missing (cutscene, resident).
  - Fail if the `GSSButton_103` hook ever fires for a click that isn't a buy (for example the hide or show of an owned decoration): then the button guess is wrong.
- [ ] **Two-player test of refusal messages.** The client's tree screen runs `CheckUnlockCost` itself and shows the game's own message before `TryToUnlockTechnology`, so a plain "no money" click never reaches the host; a refusal needs the two games to disagree. Host and client both open the tech tree on the same affordable node; the host buys it, then the client clicks it on its still-open tree. Pass: client log `the host did not apply tech tree node <TA_...> (status 1, reason 2); told the player "That's already bought." on the PC screen`, and the game's alert shows on the PC with that text. Fail if the log says "on the PC screen" but nothing shows (then `ShowMessageOnScreen` needs the clicked screen itself, not `CurrentTab`).
- [ ] **Trace: buy a sector** (still open above) would confirm `GSSButton_103` and the `DT_Cameras` row name.
- [ ] Ruins: do sectors need rubble cleared first (`AInteractableBuilding:CanBeUnblocked`), and does digging need sync (maintenance doc)?

## Sources

- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`):
  - `GSS2.hpp`: `AInteractableActor`, `APlaceableActor`, `AInteractableBuilding`, `ACentralShop`, `ABuildArea`, `ABuildingBlueprint`, `ACameraUnlockBase`, `ADecorationCamera`, `AUpgradeStationCamera`, `ACustomizationHousePart`, `ARuins`, `ARuinSpawner`, `AGSSGameState`, `AGSSPlayerCharacter`, `AGSSWorldSettings`, `UDA_BuildingUpgrades`, `UDA_SpecificBuildingUpgrade`, `UFeatureUpgrade`, `UActionManagerSubsystem`, `UGameAction` and subclasses, `UGlobalEventSubsystem`, `UUpgradeBuildingObjective`, `UGSSGameInstance`, `UGSSSaveGame`, `UPC_Upgrades`; structs `FMapIndependentBuildingSublevels`, `FUpgradingMap`, `FUnblockMapStruct`, `FSavedGasStation`, `FSavedBaseInteractableBuilding`, `FUnlockableUIState`, `FUnlockableGameplayStuffState`
  - `TechTree.hpp`, `TechTree_enums.hpp`, `GSS2_enums.hpp`
  - BP headers: `BP_TechTreeManager.hpp`, `BP_AdvencedTechnologyAsset.hpp`, `WBP_UpgradesParent.hpp`, `WBP_TechTreeSlot.hpp`, `GasStationUpgrade.hpp`, `GarageUpgrade1.hpp`
- Bytecode (`bytecode/`): `BP_TechTreeManager_C`, `WBP_TestUpgradeTree_2_0_DemoMapka_C`, `WBP_TechTreeSlot_C`, `P_PC_Workshop_C`, `P_PC_Warehouse_C`, `PC_DecorationBase_WBP_C`, `DecorationCamera_BP_C`, `UpgradeDecorationCamera_BP_C`, `WBP_CampersStatus_C`, `Gas_Station_1_BP_C`, `Garage_BP_C`, `GSSGameState_BP_C`, `PlayerCharacter_BP_C`, `ToiletDoor_BP1_C`, `Ruins_Base_C`, `Digger_BP_C`
- Object dump: 58 `DecorationCamera_BP_C` and 5 `UpgradeDecorationCamera_BP_C` on the main map, the `TA_*` technology assets, the `DA_*_DemoMapka` upgrade assets, `BP_TechTreeManager_GEN_VARIABLE` on `PlayerCharacter_BP_C`
- Traces: `research/traces/2026-12-02_workshop-restore-upgrade.log` (tab open 14.282, level up 25.833, sublevel 25.900-25.967, cutscene end 33.855), `2026-12-02_continue-from-menu.log` (load 2.617, cameras 6.329, levels 6.814), `2026-12-01_close-station-sign.log` (unlock-tag reads at 2.617)
- Related docs: `money.md`, `interaction.md`, `shop.md`, `customers.md`
