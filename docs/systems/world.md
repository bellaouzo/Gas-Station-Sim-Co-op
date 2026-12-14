# World: map layout, streaming and actor path stability

> **Status:** mapped (static: the persistent level's export, dumps, bytecode and the mod's own logs; no trace of level streaming yet). Sublevels of purchases and building levels: syncing (`building.md`). Doors, levers and switches: syncing (partly traced).
> **Sources:** `research/extracted/Game/DriveableCar_basic/Maps/DemoMapka.json` (the persistent level exported from the pak with `tools/AssetExport`: all 552 streaming entries and their packages), dump build `research/dumps/build-22000268-full` (object dump, CXX headers, bytecode, actor CSV) compared with the earlier dump `research/dumps/build-22000268` of a lower station level, the pak file list, and the GSSCoop client logs of 7 two-player sessions (2026-12-13 and 2026-12-14).
> **Needed by:** Core Sync Framework (entity ids), Station Building & Upgrades (expansions load sublevels), Save, Load & Join (the joiner's level set), DLC content (deferred), map travel.

## Summary

The gameplay map is one persistent level, `/Game/DriveableCar_basic/Maps/DemoMapka`, with 552 sublevels listed in it. There is no World Composition, no World Partition and no streaming volume: 94 sublevels are always loaded with the map, and the other 458 are loaded only when script asks. The base game has no other gameplay map in its pak; the rest are the main menu (`/Game/Maps/MenuMap/MainMenu4/Menu_Map4`), `Engine/Maps/Entry` and two test maps.
Co-op needs this for two reasons. First, every machine must have the same sublevels loaded, or the actors the host talks about don't exist on the client. Second, the mod names world actors by path, so it must know which names are stable.

Key findings:
- **Map-placed actor paths are stable.** Two dumps from different sessions and saves share 3711 placed-actor paths, with not one difference in the 47 levels loaded in both. Child actors that were cooked into a level keep their names too (`Logic_Main...Computer_GEN_VARIABLE_Computer_C_CAT_0`, `DemoMapka...Link_GEN_VARIABLE_NLP_DoorLink_C_CAT_22`, identical in both dumps). In every two-player session in the logs, the client matched all of the host's entities to its own actors (`189 of 189 host entities matched`, later `197 of 197` after a sublevel loaded).
- **Runtime-spawned objects are not stable.** They get names counting down from 2147483647 (`AI_Human_C_2147480xxx`, `GSSGameState_BP_C_2147482xxx`). One counter is shared by every runtime object, so the names depend on creation order. The mod never keys on them.
- **Most gameplay actors live in sublevels, not in the persistent level.** The pump, register and trash bins are in `Logic_Main` (`/Game/Maps/Sublevels/Logic/Logic_Main.Logic_Main:PersistentLevel.FuelStation_Bp_2`). The pump example in `docs/protocol.md` puts it under `DemoMapka`; that example is wrong.
- **The loaded set follows saved state.** Building levels, `UnlockedMaps`, `MapsToUnload`, hidden decorations and the roof decide which dynamic sublevels load. A joiner loads the host's save, so it starts with the same set, and the mod already follows the host's purchase sublevels during a session (`building.md`, "Sublevels").
- **DLC is the one source of different level sets.** 53 of the 94 always-loaded entries (32 Junkyard, 21 RV Camp) point into DLC plugin mounts that are not in the base pak. A machine that owns the DLC loads them with the map; one that doesn't, can't. The game's own save keys many actors by `PathName` (`FSavedSpawnedRuin`, `FSavedDoor`, `FSavedSwitch`, `FSavedTrashBin`), so it depends on stable placed paths as much as the mod does.

## Classes

| Class | Kind | Role |
|---|---|---|
| `World` / `Level` `DemoMapka` | engine | Persistent level. `StreamingLevels` holds 94 `LevelStreamingAlwaysLoaded` and 458 `LevelStreamingDynamic` (names `_0` to `_469` with gaps) |
| `ULevelStreamingAlwaysLoaded` | engine | Loaded with the map. The engine keeps it loaded whatever script asks; an unload request can at most hide it *(hypothesis from the engine source; not checked in game)* |
| `ULevelStreamingDynamic` | engine | "Blueprint" streaming. None sets `bInitiallyLoaded` or `bInitiallyVisible`, so all start unloaded. Read and set through `bShouldBeLoaded`, `bShouldBeVisible`, `LevelStreaming:SetShouldBeLoaded`, `LevelStreaming:SetShouldBeVisible`, `LevelStreaming:GetWorldAssetPackageFName` |
| `DemoMapka_C` | BP level script | `ReceiveBeginPlay`, `StartQuestLogicLevelBp`, `CreateUI`; loads and unloads `Intro_Sequencer` around the intro; decoration camera refs (`Camera_*`); debug keys |
| `AGSSWorldSettings` | native | `MainMapDLC` (0x03A0), `BuildingUpgrades` (0x03C8), `SaveGameActor` (0x05E0), `PartyBallLevelName` (0x0530), `Sections` |
| `AGSS2GameMode` | native | `InitManagers`. DLC manager level names `DLCJunkyardManagerLevelName` (0x0348), `DLCCinemaManagerLevelName` (0x0378), `DLCRVCampManagerLevelName` (0x03A8) |
| `UGSSGameInstance` | native | `LoadMaps`, `SaveMaps`, `CacheStreamingLevelsNames`, `CheckLevelsVisibility`, `DoesLevelFileExist`, `ConnectOtherLevelsToSaveSlot`, `SpawnEditedWall(..., MoveToLevel)`, `LoadWorldObjects`. `MapsToInstantLoad` (0x0258), `CachedStreamingLevelsNames` (0x04C0), DLC flags `bDLC*Enabled` (0x0458 to 0x045F). Delegates `OnMapsLoaded`, `OnLoadGameProgressUpdated` |
| `AInteractableActor` | native | Every upgradable building. `SetActorLevel`, `LoadMaps`, `UnloadMaps`, `PostLoadMapsEvent`; `MapsToLoad` (0x03D0), `MapsToUnload` (0x03E0) |
| `UDA_SpecificBuildingUpgrade`, `FMapIndependentBuildingSublevels` | native data | Per building level: `SubLevelsToLoad`, `SubLevelsToUnload`, `UpgradeActions`. `UBiomsFunctionLibrary:GetRelevantUpgradeMaps` resolves them |
| `AUpgradeStationCamera` / `UpgradeDecorationCamera_BP_C` | native / BP | Expansion spots (`FUpgradingMap{Name, UnloadMapName, PathStations, RuinsToRemove}`): `UnblockMap`, `GetMapsToUnblock`, `DestroyRuin` |
| `ADecorationCamera` / `DecorationCamera_BP_C` | native / BP | 58 placed in `DemoMapka`. `LoadDecorationLevel`, `UnloadDecorationLevel`, `LoadEventDecorationLevel`, `UnloadCollidingLevels`, `ShowActorsOnLevelVisible`, `ShowPreviouslyHiddenActors`. `DependingMapsLevelNames` (13 cameras, e.g. `Camera_Christmas` loads `Christmas_Enviro`, `Camera_Dino` loads `Dino_Rancho_lvl01`) |
| `AGSSGameState` | native | `UnlockedMaps` (0x08A0), `MapsToUnload` (0x08B0), `DecorationsHidden` (0x0908), `OnMapUnlocked(NameMap)` |
| `UEnterQuestZoneObjective` | native | Quest objective with a soft `Level` (0x0088): the zone sublevel it streams in, and `FOnLevelQuestZoneTriggered(LevelName)`. Used by quest 01 (`MainGame_Quest_01`), 69 and 70 (`MainGame_Quest_69`, `_70`) |
| `ALotteryMachine.MachineMapName` (0x05E0), `UFeatureUpgrade.LevelToLoad` (0x0068) | native | The lottery's sector sublevel (`machines.md`); an extra feature's sublevel (`building.md`) |
| `ULoadLevelGameAction`, `UUnLoadLevelGameAction` | native | Game action with one `LevelName` (0x0040). The quest instances (Q01, Q02, Q36, Q37, Q79) have no `LevelName` serialized, so they name no level *(hypothesis: they do nothing)* |
| `UDLCManagerSubsystem` | native world subsystem | `IsDLCEnabled`, `ActivateDLC`, `DeactivateDLC`; `DeactivatedDLCs` (0x0040) |
| `UGSSFunctionLibrary` | native | `IsDLCEnabled(WorldContext, DLCName)` (47 BP call sites), `GetStreamingLevelNameFromActor`, `GetAllActorsFromLevelMap(LevelStreaming)` |
| `DarkPortal_BP_C` | BP | Travel to another map: `ContinueJourney`, `LoadGameFromOtherMap`, `GameplayStatics:OpenLevel` |
| `ARuinSpawner` / `RuinSpawner_BP_C`, `ARuins` | native / BP | 14 spawners in `Logic_Main`; ruins spawned at runtime, saved by path in `FSavedSpawnedRuin` (`events.md`) |
| `EDLCName` | enum | `BASE`, `CUSTOMIZATION`, `PARTY_TIME`, `AIRSTRIP`, `PARADISE_ISLAND`, `SHADY_DEALS`, `JUNKYARD`, `DRIVEINCINEMA`, `RVCAMP` |

## Level inventory

From `DemoMapka.json`, checked against which levels were loaded in the two dumps (58 and 49 `Level` objects).

| Group | Always loaded | Dynamic | Notes |
|---|---|---|---|
| Base world | 41 | 0 | `DriveableCar_basic/Maps/Lighting`, `Terrain`, `Roads`, `Vista_DemoMapka`; `/Game/Maps/Demo_map_Environment`, `Demo_map_GSS_Outside`, `Demo_Map_Player_Room`, `Foliage`, `Particles`, `Sounds`, `ParkingDecals`, `GSS_Prologue`, `Electricity_Broken`, `Junkyard`; `Sublevels/Logic/Logic_Main`, `LogicGarbages`, `ParkingGarbages`; `EmployeesCaravans`, `SandPiles`, `Garage_lvl0`, `GasStation_lvl1`, `GasStation_lvl1_Addon`, `CarWash_ruined`, `CarWash_TrashSpawners`, `Warehouse`, `Warehouse_Concert`, `UpgradingStructures`, `Minigolf`, `PopularityAward_1`, `Undergound_Chamber`, `GSS_Sandstorm`, six `Decoration_*` (`Electric_Pole`, `Fence`, `Gas_Station_Benches_Side_LVL1`, `Gas_Station_Pennant_LVL1`, `Gas_Station_Posters_LVL1`, `Windmill`); `Sequencers/Sequencer_Main`; `/Game/DLC003_Airstrip/Airstrip_HangarRuins`, `/Game/Airstrip/Cine/Airstrip_Cine`; `/CollectibleItems/Collectibles`. All 41 were loaded in both dumps |
| Building levels | | 56 | `GasStation_Levels` (11, plus `RoofLevels` 5), `Warehouse` (13), `Garage_Levels` (6), `CarWash_Levels` (9), `Toilets_Levels` (5), `Parking_Levels` (4), `Fuel_Station_Levels` (2), `Logic/GarageLevel`. Follow building levels, sector purchases and the hammer's roof |
| Bought maps and rewards | | 130 | `Caravans` (8, campers), `Decoration` (63, plus `Teepee` 6, `Wagon` 5, `DenisDefenseSiren` 1), `PopularityAward` (12), `Popularity_Award_DustBowl` (9), `Minigolf` (5), `Junkyard` (5), `BusStop`, `LotteryMachine`, `FoodTruck`, `BikerDecals`, `Road/Decoration_AsphaltRoad`, `RC_Track_2`; seasonal decoration levels `Assets/Halloween/Levels` (7), `Christmas/Maps` (2), `Valentines_Day/Maps` (1). Bought or rewarded; listed in `UnlockedMaps` |
| Story and cinematics | | 9 | Quest zones `MainGame_Quest_01`, `Quests/.../MainGame_Quest_69`, `MainGame_Quest_70`; `Sequencer/Biker_Sequencer`, `Uncle_Sequencer`; `Sequencers/Intro_Sequencer`, `Outro/Outro_Seq`; `Prologue_Basketball_Destroyed`; `Upgrade/UpgradeLevel` |
| Base levels for DLC quests | | 2 | `AirStrip_Quest_04`, `AirStrip_Quest_26` (in the base pak, used by Airstrip quest zones *(hypothesis)*) |
| Leftovers | | 12 | `Maps/test` (4), `GSS_Demo`, `Demo_Map_Blockout`, `Rocks`, `Foliage_Generators`, `GarageOutline`, `Karol_Renders`, `ArtSample_CampingField`, `SoulCoasterSimple`. Development levels nothing loads *(hypothesis)* |
| DLC plugins | 53 | 249 | Below, "DLC map additions" |

16 dynamic levels were loaded in the full dump (station level 2): `GasStation_Electrocity`, `GasStation_lvl1_2Addon`, `_lvl1_4_Addon`, `_lvl2`, `_lvl2_Addon`, `Roof_GableWood_Level_2`, `Warehouse_lvl1`, `_lvl1_Addon`, `_lvl1_5_Addon`, `Parking_1`, `Toilet_1`, `PopularityAward_2`, `Decoration_Front_Old_Cars_01`, `Junkyard_01` to `_03`. The lower dump had `Roof_GableWood_Level_1` and `Warehouse_Concert_Addon` instead of some of these.
Story levels that look one-off (`GSS_Prologue`, `Electricity_Broken`, `CarWash_ruined`) are always loaded and were still loaded at station level 2 with power on, so the game hides their contents rather than unloading them *(hypothesis: by level visibility or by hiding actors)*.
17 entries also carry `PackageNameToLoad`; one loads another package than its asset (`Drive-In_Cinema_lvl_02_new` loads `Drive-In_Cinema_lvl_02`). No level is chosen by the real-world date: the seasonal levels are decorations bought like any other, and the only real-clock values found are save slot times, news dates, bark timers and photo mode (`KismetMathLibrary:Now` is called only by `BPFL_PhotoModeUtilities_C`).

## What streams at runtime

Every caller of a level stream in the bytecode: `CashShop_BP_C`, `DarkPortal_BP_C`, `DecorationCamera_BP_C`, `DemoMapka_C`, `Event_PromotionActivateParent_C`, `GSSGameState_BP_C`, `GSSPlayerController_BP_C`, `PlayerCharacter_BP_C` and `WBP_SaveSlot_C` (both `OpenLevel`), `Player_AnimationManager_C`, `UpgradeDecorationCamera_BP_C`, `WBP_CampersStatus_C`. Native callers (`AInteractableActor:LoadMaps`, `UGSSGameInstance:LoadMaps`, `ADecorationCamera:LoadDecorationLevel`, quest zones) don't show in bytecode.

| Trigger | Levels | Same on every machine through | Co-op today |
|---|---|---|---|
| Map open | the 41 base always-loaded, plus the owned DLCs' always-loaded | the map package | same, except DLC (risk 1) |
| Save load (`UGSSGameInstance:LoadMaps`, `AInteractableActor:LoadMaps`) | building levels, `UnlockedMaps`, roof, visible decorations | the save | joiner loads the host's save |
| Building upgrade (`AInteractableActor:SetActorLevel`) | `GasStation_lvlN*`, `Warehouse_*`, `Garage_*`, `CarWash_*`, `Toilet_*`, `Parking_*`, roof | building level | `BuildingShare` sends the level, `LevelStreams` the sublevels |
| Expansion spot, decoration or camper bought | `Decoration_*`, `Caravans`, depending maps | `UnlockedMaps` | `MapUnlocks`, `LevelStreams` (`building.md`) |
| Decoration hidden or shown | decoration levels | `DecorationsHidden` | `DecorationSync` |
| Decoration preview (`DecorationCamera_BP_C` while the screen is open) | the previewed decoration | nothing; one player's screen | left local on purpose (risk 3) |
| Popularity level-up (`GSSGameState_BP_C`) | `PopularityAward_N`, `Popularity_Award_DustBowl_*` | `UnlockedMaps`, `MapsToUnload` | blocked on clients; maps follow as bought maps (`quests.md`) |
| Promotion (`Event_PromotionActivateParent_C`, only child `Event_PromotionActivate_Junkyard_C`) | DLC promotion levels | `UnlockedMaps` | event blocked on clients; maps follow |
| Hammer roof swap | `Roof_*` | `RoofLevelName` | `RoofFloorShare` |
| Quest zone (`UEnterQuestZoneObjective`) | `MainGame_Quest_01`, `_69`, `_70` | quest progress | each machine streams it for its own running objective; quest lines are shared (`quests.md`) |
| Intro and cinematics (`DemoMapka_C`, `Player_AnimationManager_C`) | `Intro_Sequencer`, `Uncle_Sequencer`, `Biker_Sequencer` | the story scene | each machine plays the scene (`quests.md`, "Prologue scene") |
| Lottery section, extra feature | `LotteryMachine`, `UFeatureUpgrade.LevelToLoad` | `UnlockedMaps` / `UnlockedFeatures` | lottery section as a bought map; a feature's level isn't streamed on clients (`building.md`) |
| Map travel (`DarkPortal_BP_C:ContinueJourney`) | another persistent map (DLC) | none | not handled; travel would leave the session |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `ULevelStreaming.bShouldBeLoaded`, `bShouldBeVisible` on each entry of `UWorld.StreamingLevels` | bool | **The real loaded set.** Must match on every machine | stream calls, native `LoadMaps` |
| `AGSSGameState.UnlockedMaps` (0x08A0), `MapsToUnload` (0x08B0) | `TArray<FName>` | Sublevels unlocked by purchases and rewards, and ones removed. Saved | purchases, popularity, promotions |
| `AGSSGameState.DecorationsHidden` (0x0908) | `TArray<FName>` | Decoration levels the player hid. Saved | decoration screen |
| `FSavedGasStation.GasStationLevel`, `GarageLevel`, `MagazineLevel`, `CarWashLevel`, ...; `RoofLevelName` (0x50) | int32, FName | Building levels; their sublevels follow through `FMapIndependentBuildingSublevels` | building upgrade, hammer |
| `AInteractableActor.CurrentActorLevel` (0x0368), `MapsToLoad` (0x03D0), `MapsToUnload` (0x03E0) | int32, `TArray<FName>` | Per building: level and the sublevels it needs | `SetActorLevel` |
| `UDLCManagerSubsystem.DeactivatedDLCs` (0x0040); `UGSSSaveGame.EnabledDLCs`, `SavedDeactivatedDLCs` | sets, arrays | DLCs active in this save (owned is not the same as active) | PC DLC screens |
| `UGSSGameInstance.bDLC*Enabled` (0x0458 to 0x045F), `DLCOwnershipData` | bool, array | Owned and mounted DLCs on this machine | startup |
| `FSavedSlotStruct.GameMapName`, `LevelName`, `ConnectedSaveSlotsForOtherLevels` | strings | Which persistent map the save is for, and other maps' save slots | map travel |

## Flow

Static only; nothing here is traced.

1. **Map load.** The menu calls `GameplayStatics:OpenLevel` with `DemoMapka`; the always-loaded sublevels come in with it. `UGSSGameInstance:InitLoadGame` / `StartLoadingGame`, then `LoadMaps` (N) loads the saved set, reporting through `OnLoadGameProgressUpdated(CurrentProgress, MaxProgress, LoadedMap, LoadGameCompleted)` and ending with `OnMapsLoaded`. Each building runs `LoadGameBeginPlay`, `SetActorLevel(Level, bLoadedFromSaveGame=true, ...)`, `LoadMaps(true)`, `PostLoadMapsEvent` *(hypothesis on order)*. `LoadWorldObjects`, `LoadWalls`, `LoadShelves`, `LoadDecorations`, `LoadRuins` then spawn the saved runtime actors, which get the unstable `_2147xxxxxx` names.
2. **Building upgrade.** `AInteractableActor:SetActorLevel` reads `UBiomsFunctionLibrary:GetRelevantUpgradeMaps` (building type, level), fills `MapsToLoad` / `MapsToUnload`, calls `LoadMaps` / `UnloadMaps` and `PerformUpgradeActions`. Station level 1 to 2 swaps `Roof_GableWood_Level_1` for `_Level_2` and adds `GasStation_lvl2` and `GasStation_lvl2_Addon` (the two dumps).
3. **Expansion spot.** `UpgradeDecorationCamera_BP_C` calls `GameplayStatics:GetStreamingLevel`, `LoadStreamLevel`, `UnloadStreamLevel` for an `FUpgradingMap` and `GSSFunctionLibrary:GetAllActorsFromLevelMap`; `CanUnload` checks `LevelStreaming:IsLevelLoaded`.
4. **Decorations.** `DecorationCamera_BP_C`'s ubergraph loads and unloads `DecorationMap.Name` levels, adds them to `UnlockedMaps`, checks `LevelStreaming:IsLevelVisible`, calls `DecorationCamera:LoadEventDecorationLevel` and then `LoadDependingMaps`.
5. **Popularity reward.** `GSSGameState_BP_C` on `OnHappyAngryPopularityLevelUp` reads `PopularityRewardsDataAsset.RewardPerLevel`: `MapsToUnlock` through `LoadStreamLevel` into `UnlockedMaps`, `MapsToRemove` through `UnloadStreamLevel` into `MapsToUnload`.
6. **Map travel.** `DarkPortal_BP_C:ContinueJourney` reads `ULevelTeleporterDataAsset.MoneyCostPerTargetMap`, pays, saves, `ConnectOtherLevelsToSaveSlot`, then `LoadGameFromOtherMap` and `OpenLevel`. Each map has its own save slot (`money.md`).

## Actor naming rules

| Kind | Example | Stable across machines? | How the mod names it |
|---|---|---|---|
| Placed in the persistent level | `.../DemoMapka.DemoMapka:PersistentLevel.FuelPriceBoard_BP_2` | yes | path (`EntityKind::Path`) |
| Placed in a sublevel | `.../Logic_Main.Logic_Main:PersistentLevel.CashShop_BP_2`, `.../Warehouse_lvl1.Warehouse_lvl1:PersistentLevel.MagazineShelf3` | yes, while that sublevel is loaded | path; unresolved until the level loads |
| Child actor cooked into a level | `.../Logic_Main.Logic_Main:PersistentLevel.Computer_GEN_VARIABLE_Computer_C_CAT_0` | yes (same in both dumps) | path |
| Child actor of a runtime actor | `mask_stealing_AmericanCar_MaskBack_C_CAT_2147480348`, `DESTROYED_Wheel_BP_C_CHILDACTOR_*` | no | through its parent's host id |
| Spawned by the save on every machine | `SmallStandSoftDrinks_lvl1_C_2147xxxxxx`, `SnapPoint_Wall_C_*` | no | class path plus position (`EntityKind::Placed`) |
| Spawned by host-only logic | customers, cars, car parts, trash dropped at runtime | no, and absent on clients | id from the host |
| Singletons spawned at start | `GlobalGameEventManager`, `GSSGameState_BP_C_2147482xxx`, world subsystems | name no, one per world yes | by class (`CachedObject`) |

359 of the 4194 actors in the full dump had a `_2147xxxxxx` name: 356 in the persistent level and 3 in sublevels (AI controllers of placed pawns). Runtime spawns land in the persistent level unless the spawner picks a level (`SpawnEditedWall`).

**What the mod keys by path.** Every path key is taken only from an actor with `RF_WasLoaded` (loaded from a package, so cooked in):
- `EntityRegistry::add` for the shared station classes (`Shelf`, `FuelStation`, `CashShop`, `TrashBin`, `CarLift`, `Computer`, `CarWashStation`, `PlayerVehicle`); others fall back to class plus position.
- `CollectibleShare` (cards), `KeyPickupShare` (key items), `LevelTrunks` (trunks placed in a level), `Placements` (`from_level`), `WallParts` (wall slots).
- `ToggleShare` (doors, levers, switches) uses a row index plus the actor's position instead, matched within 1 m, because the car wash levers are child actors of a building that isn't cooked into a level.

Rules:
- Never key on a `_2147xxxxxx` name.
- A path entity may live in a sublevel the client hasn't streamed yet; the 2 s retry covers async loading, but not a level the client never loads (missing DLC).
- The host rescans the shared classes every 2 s, so actors of a sublevel that loads later get ids then. When a sublevel unloads, its actors die and the host sends `EntityGone`; if it comes back, they get new ids. Clients keep the ids of unloaded actors and rebind them by path.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| Poll of `bShouldBeLoaded` / `bShouldBeVisible` on the `LevelStreamingDynamic` entries | poll | **Host:** `LevelStreams` reads the purchase sublevels and sends changes as `LevelState`. Catches native loads that no UFunction hook sees |
| `LevelStreaming:SetShouldBeLoaded`, `LevelStreaming:SetShouldBeVisible` | call | **Client:** how `LevelStreams` applies the host's state |
| `AInteractableActor:SetActorLevel` (N) | call | **Client:** applies the host's building level (`BuildingShare`); the sublevels follow |
| `ADecorationCamera:LoadDecorationLevel` / `UnloadCollidingLevels` (N) | call | **Client:** applies a bought map (`MapUnlocks`) |
| `GameplayStatics:LoadStreamLevel` / `UnloadStreamLevel` | pre | Not hooked. Blocking them would also block the client's own save load, quest zones and cinematics, which must stay local |
| `DLCManagerSubsystem:ActivateDLC` / `DeactivateDLC` (N) | pre / post | **Later (DLC):** client blocks and asks; host broadcasts |
| `DarkPortal_BP_C:ContinueJourney` | pre | **Later:** block on clients during a session |
| `UGSSGameInstance:LoadMaps` (N), `OnMapsLoaded` | post | Both: the save's sublevels are in; a safe point to compare level sets *(hypothesis: fires once per load)* |

## Authority plan

| Decision / change | Who decides | Clients do | Status |
|---|---|---|---|
| Purchase and building sublevels | **host** | Apply `BuildingLevel`, `MapUnlocked`, `LevelState` | syncing (`building.md`) |
| Decoration levels hidden or shown | **host** | Apply `DecorationsHidden` | syncing |
| Popularity reward and promotion maps | **host** | Blocked locally; maps follow as bought maps | syncing |
| Quest zones and cinematic sublevels | each machine, from the shared quest state | Stream them locally | local by design |
| Decoration preview | the player at the screen | Local | local by design |
| Always-loaded DLC sublevels | nobody (the DLC files on each machine) | Can't load a DLC they don't own | mismatch only warned (risk 1) |
| Active DLC sections (`DeactivatedDLCs`) | **host** | Apply the host's set | not synced (DLC deferred) |
| Map travel | **host**, once a session can follow | Blocked | not handled |

## Sync design

Implemented (protocol 28, `game/building/LevelStreams`, `core/sync/BuildingSync`; details in `building.md`, "Sublevels"):

| Message | Dir | Fields |
|---|---|---|
| `LevelState` (122) | H to C | `str level` (short package name), `bool loaded`, `bool visible`. Changes of tracked purchase sublevels within 30 s of a purchase; every tracked sublevel to a joiner |
| `BuildingLevel`, `MapUnlocked`, `DecorationsHidden` | H to C | The saved state the game's own code turns into sublevels on the client |

Implemented for risk 2: a **sublevel part in the desync check** (bit 64, `desync.md`, "Sublevels"; `core/sync/LevelSet`). Both sides hash the sorted short names of the `LevelStreamingDynamic` entries with `bShouldBeLoaded` set, plus a bit for `bShouldBeVisible`. Only `/Game/` packages count (no DLC), and the levels that are local by design are left out (quest zones, `*_Sequencer`, `*_Seq`, `/Game/Sequencers/`, `Prologue_Basketball_Destroyed`, `UpgradeLevel`). A machine with its PC screen open leaves the part out, which covers decoration and camper previews. A difference on two checks in a row makes the client ask for a resync; the host answers with `LevelSet` (37), its whole counted set, since `LevelState` can't name what only the client has loaded. The client logs the names that differ once and applies the host's state to each. That covers any stream the tracked list misses, without hooking `LoadStreamLevel`. Generic pieces: none fit; the field mirror and call forwarding work on actors, and a level isn't one.

## Risks for co-op

1. **Different DLCs, different levels.** The 53 always-loaded Junkyard and RV Camp entries load only where the DLC is installed, and dynamic DLC levels only exist there. A host with the Junkyard DLC registers its DLC actors by path; a client without it never resolves them, and its log shows `N of M host entities matched ... not found locally yet`. A client with a DLC the host lacks has DLC actors and DLC managers nobody drives. The handshake already warns about different DLCs and allows the session.
2. **Purchase sublevels only.** `LevelStreams` follows the sublevels named by purchases, buildings and upgrade cameras. A dynamic level loaded any other way on the host (a native path no list names) isn't sent right away. The desync check's sublevel part now compares the full sets every 10 s and fixes a difference after about 20 s; DLC levels and the levels left out as local are still not compared.
3. **The 30 s window.** `LevelStreams` sends changes for 30 s after a purchase. A decoration preview the host opens in that window could reach clients as a load *(hypothesis; the preview usually comes before the purchase)*.
4. **Hidden always-loaded levels keep their actors.** If an unload request on an always-loaded level only hides it, its actors stay findable by class and path, so a shared class there (a trash bin in `CarWash_ruined`, say) is still registered and synced while invisible *(hypothesis)*.
5. **Reloaded sublevels reset.** A sublevel that unloads and loads again recreates its placed actors from the package: the same paths, fresh state. Anything the save hides by path (taken cards, opened doors, removed ruins) has to be applied again by the game; if it isn't, that actor reappears.
6. **Child actors of buildings.** Child actors that are not cooked into a level (the car wash levers inside `CarWashStation_BP_C`) get names that depend on when they were created. Anything new that keys such actors must use the parent's id or a position, as `ToggleShare` does.

## DLC map additions

Listed only; DLC work is deferred. None of these packages is in the base pak (`pakchunk0-WindowsNoEditor.pak` holds only base content and the `CollectibleItems` and `MenuSystemPro` plugins), so none loaded on the machine that made the dumps.

| DLC (`EDLCName`) | Mount | Always loaded | Dynamic | What |
|---|---|---|---|---|
| `CUSTOMIZATION` | `/DLC001_Customization/Maps/` | 0 | 91 | Roof types and materials (`CustomizationRoofs`, 70), decorations (14), garage, gas station and warehouse variants (7) |
| `PARTY_TIME` | `/DLC002_PartyTime/Maps/` | 0 | 16 | Party spot, ice cream stand, `Dino_Rancho_lvl01` |
| `AIRSTRIP` | `/DLC003_Airstrip/` | 0 (2 in the base pak) | 52 | Airstrip areas, landmarks, `CrashSite`. `Airstrip_HangarRuins` and `Airstrip_Cine` are base-pak always-loaded levels |
| `JUNKYARD` | `/DLC006_CarJunkyard/` | 32 | 45 | Workshop, chemical bath, exhibition, office, parking, gates, `Junkyard_CarCrusher`, `Junkyard_Quests`, landmarks (7) |
| `DRIVEINCINEMA` | `/DLC007_DriveInCinema/Maps/` | 0 | 14 | Drive-in cinema levels |
| `RVCAMP` | `/DLC008_RVCamp/Maps/` | 21 | 31 | Camp spots (8), BBQ, gym, sauna, laundry, shooting range, concert, cousin's house and trailers, landmarks (6), `RVCampQuests`, `Lighting_RV` |
| `PARADISE_ISLAND`, `SHADY_DEALS` | none in `DemoMapka` | | | No sublevels here; Paradise Island is probably a separate map reached by `DarkPortal_BP_C` *(hypothesis)* |

## Randomness

- `DemoMapka_C:AddPartWithRandomSettings`: `RandomFloatInRange`, `RandomIntegerInRange` (junkyard car part stats), reached from the level script's debug-key graph; probably a debug cheat *(hypothesis)*.
- `Event_Sandstorm_C` and `ARuinSpawner:TrySpawnRuin`: in `events.md` and `rng.md`.
- No level is picked at random: every dynamic load names its level from data or saved state.

## Open questions / next traces

- [ ] **Probe: the full level set on both machines.** In a session, dump every `UWorld.StreamingLevels` entry with its package, class, `bShouldBeLoaded`, `bShouldBeVisible` and whether its level is loaded, on host and client, and diff them. Settles risk 2, whether unload requests on always-loaded levels hide them (risk 4), and what `CarWash_ruined`, `Electricity_Broken` and `GSS_Prologue` look like once built over.
- [ ] **Trace: building upgrade.** Upgrade the gas station on the PC. Watch `AInteractableActor:SetActorLevel`, `LoadMaps`, `UnloadMaps`, `PerformUpgradeActions`, `UBiomsFunctionLibrary:GetRelevantUpgradeMaps`, `GameplayStatics:LoadStreamLevel`. Do the native loads go through `LoadStreamLevel`?
- [ ] **Trace: save load.** Continue a save from the menu. Watch `GSSGameInstance:InitLoadGame`, `LoadMaps`, `CheckLevelsVisibility`, `CacheStreamingLevelsNames`, `OnLoadGameProgressUpdated`, `OnMapsLoaded`, every `LoadStreamLevel`.
- [ ] **Trace: decoration camera.** Open the decoration screen, preview, buy and hide a decoration. Watch `ADecorationCamera:LoadDecorationLevel`, `UnloadDecorationLevel`, `UnloadCollidingLevels`, `ShowActorsOnLevelVisible`, `IsDecorationShown`. Shows whether hiding unloads a level or hides its actors.
- [ ] **Trace: DLC section toggle** (DLC owners only, deferred). Close and reopen a DLC section on the PC; watch `DLCManagerSubsystem:ActivateDLC` / `DeactivateDLC` and whether its always-loaded levels change.
- [ ] Does a sublevel that unloads and loads again bring back trash, cards or ruins the save had removed (risk 5)?
- [ ] Are the host's and client's logs from the same PC? The 189 of 189 matches prove stable names across processes and saves; two PCs should give the same result, since names come from the cooked packages.

## Doors, levers and switches

Placed interactables with an on/off state that a player sets by clicking (`SimpleInteraction`). Before co-op shared them, each machine kept its own copy. That mattered when AI on the host waits on one: a client pulled the warehouse lever and saw the big doors open, but the host's doors stayed shut, so the host's delivery truck could not drive in.

### What toggles

| Row | Class (instances in the full dump) | State | Click | Apply on a client | Sources |
|---|---|---|---|---|---|
| 0 warehouse door lever | `OpenMagazine_C : AInteractableBuilding` (`Logic_Main...OpenMagazine_2`) | **`GSSGameState.bMagazineEnabled`** (bool, 0x370) | `OpenMagazine_C:SimpleInteraction`, then `Item:SimpleInteraction` (N), then `OpenMagazine_C:ActiveStation`, which toggles the flag and plays the lever montage | `ActiveStation()`; writes the flag if that didn't change it | trace (below), bytecode |
| 1 warehouse side door | `MagazineDoor_BP_C : MagazineDoor_Base_BP_C : AInteractableActor` (`DemoMapka...GarageDoor_2`, `GarageDoor2`) | `MagazineDoor_Base_BP_C.bDoorOpened` (bool); `bUnLocked` for the key lock | `MagazineDoor_BP_C:SimpleInteraction`: `TryUnlockDoor` (checks the local player's `ItemInventory` for the key), then `OpenDoor(Instigator)`; `Timeline_0` swings the `Door` mesh | `OpenDoor(Instigator = own pawn)` | trace (click), bytecode |
| 2 station open sign | `OpenGasStation_C : AInteractableBuilding` (`DemoMapka...OpenGasStation_2`) | `InteractableBuilding.bIsBuildingOpen` *(hypothesis: the field `OpenCloseBuilding` sets and `GetIsBuildingOpen` reads)* | `OpenGasStation_C:SimpleInteraction`, `InteractableBuilding:OpenCloseBuilding` (N), `SpecialOpenCloseEvent`, `GSS_PlayerOverlay:GasSignOpenClose`, **`GSSGameState:SendAllNpcsHome`** on close, logo and lights | `SimpleInteraction(Pawn = own pawn)`, with `AIHumanBase_BP_C:GoToHome` skipped during the call when the host's customers are shown | `2026-12-01_close-station-sign.log` 4.400 / 52.768, bytecode |
| 3 car wash lever | `CarWashLever_BP_C` (child actor `TurnOnOffStationLever` of `CarWashStation_BP_C`) | `LeverIsOn` (bool) | `SimpleInteraction` flips `LeverIsOn`, fires `LeverStateChanged` and `GlobalEventSubsystem.OnCarWashOpenStateChanged` | `SimpleInteraction(Pawn)` | bytecode |
| 4 car wash auto lever | `GenericLever_BP_C` (child actor `AutomaticOnOffLever` of `CarWashStation_BP_C`) | `LeverIsOn` (bool) | `SimpleInteraction` flips `LeverIsOn`, fires `LeverStateChanged` | `SimpleInteraction(Pawn)` | bytecode |
| 5 sewer doors | native `ADoor` (`SewerDoor_01_BP_C`, `SewerDoor_02_BP_C`, `Sewer_LockedDoor_BP_C`, `SewerManhole_01_BP_C`, in `Undergound_Chamber`) | `ADoor.ActiveDoorState` (`EDoorState`: OPEN 0, CLOSED 1, LOCKED 2); saved as `FSavedDoor` by path | each BP's `SimpleInteraction`, then `Item:SimpleInteraction` (the native door logic) | `SetDoorState(NewState)` (native) | headers, bytecode |
| 6 sewer switches | native `ASwitch` (`Sewer_SwitchElectro_BP_C`, `SewerValve_01_BP_C`) | `ASwitch.ActiveSwitchState` (`ESwitchState`: ON 0, OFF 1); saved as `FSavedSwitch` | as above; `Sewer_SwitchElectro_BP_C` then calls `Door:SetDoorState` | `SetSwitchState(NewState)` (native) | headers, bytecode |
| 7 warehouse side door lock | the same `MagazineDoor_BP_C` actors as row 1 | `MagazineDoor_Base_BP_C.bUnLocked` (bool). Only ever opens | none of its own; row 1's click runs `TryUnlockDoor(out Unlocked)`, which looks for the key with `FindSoftItem` in the local player's `ItemInventory`, sets `bUnLocked`, destroys the lock meshes (`LockUp`, `LockDown`, `StaticMesh`, `StaticMesh1`, `StaticMesh2`) and broadcasts `GlobalEventSubsystem.OnWarehouseDoorUnlocked` | set `bUnLocked` and destroy those five components (no key needed); never locks again | bytecode, headers, actor CSV (an unlocked door has only the `Door` and fog meshes left) |
| 8 station generator | `Generator_BP_C : AGenerator` (`DemoMapka:PersistentLevel.Generator2_3`) | `AGenerator.HasElectrocity` (bool, 0x3F8). Only ever goes on | `Generator_BP_C:SimpleInteraction`: `Item:SimpleInteraction`, `CanBeInteractable` (false once powered; true while `MainGame_Q_02_ElectricCable` is followed), then `GetEventFromClass(ElectrocityEvent_C)` and `ActivateEvent(!HasElectrocity)` and `GeneratorSound` | `ElectrocityEvent_C:ActivateEvent(true)`, so the generator's `GeneratorEvent` and the event's `OnEnergy` power every `Electrocity` actor; see Station power below. Never turned off again | bytecode, headers |

Traced flow of the lever (`2026-12-01_pc-order-and-delivery.log` 103.289, `2026-12-03_products-truck-arrival-exit.log` 107.158): `OpenMagazine_C:SimpleInteraction`, `Item:SimpleInteraction`, `OpenMagazine_C:ActiveStation`, then in the same frame `GarageDoor_AnimBP_C:AnimNotify_CloseDoors` (first trace) or `AnimNotify_OpenDoors` (second) and `PlaySoundAttached`. So one pull toggles, and the flag changes inside `ActiveStation`.

Not in the table:
- **The big warehouse doors** `GarageDoor_BP_C` (`DemoMapka...GarageDoor_BP_2`, `GarageDoor_BP2_5`) have no state of their own. Their `GarageDoor_AnimBP_C` reads `GSSGameState.bMagazineEnabled` every update, opens or closes, and uses a sphere trace (`HasCollision`) so it doesn't close on something. They follow row 0.
- **Toilet door** `BP_ToiletDoor_C`: opens from its own box overlap (`OpenDoorR`, two timelines) and closes again, on each machine. Left local; it looks the same wherever someone walks through *(hypothesis: puppets and replicas trigger the overlap; if not, other players' walk-ins don't swing it)*.
- **Wall parts** `Customization_Door_BP_C`, `BP_Concrete_Door_C`, `Magazine_door_C`, `Magazine_door2_C`, `Magazine_BigDoor_C` are `ACustomizationHousePart` walls (paint, decals); no open state.
- **Truck and car doors** sync with their vehicles (`orders.md`, `TruckDoor`).
- **`CarLift_BP_C`** belongs to repairs. Buttons (`UfoResetButton_BP_C`, `DiggerResetButton_BP_C`, `GSS_Minigolf_StartButton_BP_C`) have no lasting state.
- **Lights:** no player-clicked light switch exists. Lamps (`Light_Base_C`, `B_*Lamp*_C`) follow the clock and `EnableElectrocity`.

### Station power (row 8)

Tutorial quests 01 and 02 have the player start the generator. Power only goes from off to on:
- **The click.** `Generator_BP_C:SimpleInteraction` finds the `ElectrocityEvent_C` (spawned by quest 01 with `bEnableEvent` false) and calls `ActivateEvent(!HasElectrocity)`. The event's `ActivateEvent` powers on when `IsGameplayStuffUnlocked(Electricity)` or its own `bIsEventEnabled` is set: for every generator in `GSSGameState.GameplayStuffs` it binds `OnEnergy` to `OnElectricityEvent` and calls `GeneratorEvent(true)`. Otherwise it calls `GeneratorEvent(false)`.
- **`GeneratorEvent(bOn)`** sets `HasElectrocity`, broadcasts `OnElectricityEvent(bOn)` and runs the generator's timeline. `OnEnergy(bOn)` sets the event's `Elecricity` and calls `EnableElectrocity(On)` on every actor in `GameplayStuffs` and `PlaceableActors` that implements `/Script/GSS2.Electrocity`: lights, the office PC, pumps, the register, the open sign, the arcade, radios and the fuel price boards.
- **Loading.** `ElectrocityEvent_C:InitializeEvent` makes the same check, so a save with the event enabled or Electricity unlocked starts powered. Quest 02's last objective unlocks Electricity and loads `GasStation_Electrocity` (shared as a sublevel by `BuildingShare`).
- **No outages.** Only `Generator_BP_C` and `ElectrocityEvent_C` call `GeneratorEvent`, and nothing calls it with false once Electricity is unlocked.

In co-op (`game/building/StationPower.cpp`): a client's generator click goes to the host like any row. The host clicks its own generator with its own pawn, so its quest and its `CanBeInteractable` decide. A client applies the host's on state through its own `ElectrocityEvent_C:ActivateEvent(true)`. If `HasElectrocity` is still off after that, it calls `GeneratorEvent(true)` directly. Without any `ElectrocityEvent_C` (for example before the quest state reaches the client), it logs that once, calls `GeneratorEvent` and `EnableElectrocity` on every `Electrocity` actor itself, then plays `GeneratorSound`. Joiners load the host's save and come up powered; the joiner snapshot covers the rest. The row is latched: a client never turns the power off from the host's state.

Open questions:
- [ ] **Quest 02's first objective** (`InteractionObjective`) completes on `OnInteraction`, which the player's interaction component may fire, not `SimpleInteraction`. If the host's own click for a client doesn't finish it, the quest share's report from the client has to.
- [ ] **Trace:** client starts the generator in quest 02. Expect in the client log `[doors] asked the host to use the station generator at (...)`, then on the host `player 2 used the station generator; it is now 1`, and on the client `[power] power switched on through ElectrocityEvent_C` and `set the station generator to the host's state 1`. Lights and the PC come on in both games.

### What the delivery driver waits on

`GoToMagazine_C` reads none of these: its call list is `IsEmpty` on the truck's `ItemInventory`, `GetHandleActor`, `FindAndAddAsCustomer` and `CloseVehicleDoors` (`orders.md`). The only readers of `bMagazineEnabled` are `GarageDoor_AnimBP_C`, `OpenMagazine_C` and `Event_Thief_C`. So the truck is most likely held back physically by the closed doors' collision on the host *(hypothesis)*; a native check in `UAIManager` would read the same flag. Either way the fix is the host's flag.

### Implemented: shared doors, levers and switches (protocol 31, `game/building/ToggleShare`)

One table (`game/building/ToggleTable.cpp`, the rows above) and one module, under `[Sharing] ShareDoors` (on):
- **Identity:** a row index plus the actor's location, matched to the nearest actor of the row's class within 1 m. Locations work for child actors too (the car wash levers), whose names differ between machines.
- **Client click:** a block hook on each row's `SimpleInteraction` skips it while joined as a client and sends action 30 (`u8 row, Vec3 pos, u8 unlock`) to the host.
- **Locked side door:** the key check reads the clicking player's own inventory, so a client whose copy is still locked calls `TryUnlockDoor` itself first. With the key its copy unlocks (lock meshes gone, its own `OnWarehouseDoorUnlocked`) and the click goes to the host with `unlock` 1; without it the click stays local and the game shows the locked door as usual. Every side door click from an unlocked copy carries `unlock` 1. The host then opens its own lock the way row 7 applies it, so its lock meshes go too. If its `TryUnlockDoor` still says locked afterwards (the check may only look for the key), it calls `OpenDoor(own pawn)` instead of `SimpleInteraction`. Row 7 then carries the unlock to every client and to joiners. A client never locks its copy again from the host's state (`ToggleTargets::step`, latched).
- **Host:** calls `SimpleInteraction` on its own actor with its own pawn, as if the host had clicked, so its AI sees the change. The host's own clicks just run.
- **State:** the host reads every row's state 4 times a second and sends changes as `WorldToggles` (140: list of `u8 row, Vec3 pos, u8 state`). Joiners get every state.
- **Client apply:** when its state differs from the host's, the client calls the row's apply function on its own actor (above), so animations and sounds play. If the state still differs 3 s later, rows 0, 5 and 6 write the field directly; the others call the function again every 10 s.
- **Field mirror:** not used. It writes values and calls an update function, but these toggle functions flip the state, so writing first and calling after would undo it. Row 0's flag alone would mirror, but the lever's montage and the doors' sound only come from `ActiveStation`.

### Open questions

- [ ] **Trace: client opens the warehouse doors** (the main case). Host and client in a session with a products order on its way. Client pulls the warehouse lever. Expect in the client log `asked the host to use the warehouse door lever`, then `the host used the warehouse door lever`; in the host log `player 2 used the warehouse door lever; it is now 1` and `the warehouse door lever at (...) is now 1`. The host's doors open and the truck drives in.
- [ ] **`OpenDoor` on the side door: toggle or open only?** `MagazineDoor_BP_C:ReceiveTick` uses `RetriggerableDelay` and `NavLinkProxy:HasMovingAgents` (`DoorLink`), so it may close by itself, and AI opens it through `OnSmartLinkReached_Event_0`. `OpenDoor` and the timeline didn't show in the products-truck trace (muted, or the door was locked). Trace: click the side door twice with `MagazineDoor_BP_C:OpenDoor`, `Timeline_0__FinishedFunc` and `TryUnlockDoor` under `[Params] Functions`, and read `bDoorOpened` (CoopProbe) before and after; note whether it closes by itself. Settles whether `bDoorOpened` flips at the start or the end of the swing.
- [ ] **Station sign state field.** Is `bIsBuildingOpen` on `OpenGasStation_C` the open state, or `GSSGameState.bGasStationEnabled`? Probe both before and after a click. Also check that `SimpleInteraction` does nothing while the player holds something (`CanBeInteractable` reads `GetHandleActor`); the client then retries every 10 s.
- [ ] **Locked side door, two players.** A client with the key unlocks it (above). Unverified: that `TryUnlockDoor` returns `Unlocked` true on a door that is already unlocked (if not, the host's fallback `OpenDoor` is used); that the five destroyed components are exactly the lock; and whether the host's save keeps a door unlocked this way, since the host's game doesn't broadcast `OnWarehouseDoorUnlocked` for it (no listener was found in the dump besides the delegate itself; `MagazineDoor_BP_C`'s ubergraph also reads `IsGameplayStuffUnlocked`, which may unlock it on load).
- [ ] **Sewer rows** are untested; the underground chamber may only load on some saves.

## Sources

- Persistent level: `research/extracted/Game/DriveableCar_basic/Maps/DemoMapka.json` (`tools/AssetExport`; `LevelStreamingAlwaysLoaded` and `LevelStreamingDynamic` exports with `WorldAsset` and `PackageNameToLoad`, `DecorationCamera_BP_C` properties), `DemoMapka.bp.txt` (level script). Pak file list from `AssetExport --list .umap` and `--list .uasset`.
- Quests: `research/extracted/Game/Quests/MainQuestLine/` (`MainGame_Q_01_O_01_EnterGasStation`, `MainGame_Q_69_O_01_FindSewerEntrance`, `MainGame_Q_70_O_01_GetToTheCore` for quest zone levels; Q01, Q02, Q36, Q37, Q79 for the empty level actions), `research/extracted/TUTORIAL-SUMMARY.md`.
- Headers: `research/dumps/build-22000268-full/CXXHeaderDump/GSS2.hpp` (`AGSSWorldSettings`, `AGSS2GameMode`, `UGSSGameInstance`, `AInteractableActor`, `AGSSGameState`, `ADecorationCamera`, `FEventMaps`, `UEnterQuestZoneObjective`, `ALotteryMachine`, `UFeatureUpgrade`, `ULoadLevelGameAction`, `UDLCManagerSubsystem`), `GSS2_enums.hpp` (`EDLCName`)
- Object dumps: `research/dumps/build-22000268-full/UE4SS_ObjectDump.txt` and `research/dumps/build-22000268/UE4SS_ObjectDump.txt` (`World` and `Level` objects, `:PersistentLevel.` actor paths, `_CAT_` child actors)
- Bytecode: `research/dumps/build-22000268-full/bytecode/` (every caller of `LoadStreamLevel`, `UnloadStreamLevel` and `OpenLevel` listed under "What streams at runtime")
- Actor CSV: `research/dumps/build-22000268-full/*-ue4ss_actor_data.csv` (class, transform and meshes, no object names)
- Mod logs: `GSSCoop/logs/gsscoop-client-20261213-*.log` and `-20261214-*.log` (`[entities] N of N host entities matched to local actors`, `sublevel ... like the host's`)
- Mod: `mod/GSSCoop/src/game/engine/EntityRegistry.cpp`, `game/SyncSystems.cpp`, `game/building/LevelStreams.cpp`, `BuildingShare.cpp`, `ToggleShare.cpp`, `ToggleTable.cpp`, `game/items/CollectibleShare.cpp`, `game/quests/KeyPickupShare.cpp`, `game/customers/LevelTrunks.cpp`, `core/sync/BuildingSync.h`
- Doors and levers: traces `2026-12-01_pc-order-and-delivery.log`, `2026-12-03_products-truck-arrival-exit.log`, `2026-12-01_close-station-sign.log`; bytecode `OpenMagazine_C`, `GarageDoor_AnimBP_C`, `MagazineDoor_BP_C`, `OpenGasStation_C`, `CarWashLever_BP_C`, `GenericLever_BP_C`, `Sewer*_BP_C`, `GoToMagazine_C`, `Event_Thief_C`, `BP_ToiletDoor_C`; headers `OpenMagazine.hpp`, `MagazineDoor_BP.hpp`, `MagazineDoor_Base_BP.hpp`, `GSS2.hpp` (`ADoor`, `ASwitch`, `AInteractableBuilding`, `FSavedDoor`, `FSavedSwitch`)
