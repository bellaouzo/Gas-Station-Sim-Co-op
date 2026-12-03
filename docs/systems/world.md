# World: map layout, streaming and actor path stability

> **Status:** draft (static: dumps and bytecode; not traced).
> **Sources:** dump build `research/dumps/build-22000268-full` (object dump, CXX headers, bytecode, actor CSV), compared with the earlier dump `research/dumps/build-22000268` of a lower station level. No trace touches level streaming yet.
> **Needed by:** Core Sync Framework (entity ids, including runtime-spawned actors), Station Building & Upgrades (expansions load sublevels), DLC content, map travel.

## Summary

The gameplay map is one persistent level, `/Game/DriveableCar_basic/Maps/DemoMapka`, plus sublevels that the game loads and unloads as the station grows (building levels, decorations, popularity rewards, promotions, DLC areas). There is no World Composition and no streaming volume: every sublevel is listed in the persistent level and switched by script.
Co-op needs this for two reasons. First, every machine must have the same sublevels loaded, or actors the host talks about don't exist on the client. Second, the mod names world actors by path, so it must know which names are stable.

Key findings:
- **Map-placed actor paths are stable.** Two dumps from different sessions and saves share 3711 placed-actor paths. In the 47 levels loaded in both, there is not one difference. All differences come from different sublevels being loaded.
- **Most gameplay actors live in sublevels, not in the persistent level of `DemoMapka`.** The pump, register and trash bins are in `Logic_Main` (for example `/Game/Maps/Sublevels/Logic/Logic_Main.Logic_Main:PersistentLevel.FuelStation_Bp_2`). `docs/protocol.md` gives the pump under the `DemoMapka` persistent level as its example; that example is wrong.
- **Runtime-spawned objects get names counting down from 2147483647** (`AI_Human_C_2147480xxx`, `DLCManagerSubsystem_2147481475`). This is UE4's fast unique-name path in cooked builds *(hypothesis on the mechanism)*. One counter is shared by every runtime object, so these names depend on creation order and are not stable across machines.
- **The game's own save keys many actors by `PathName`** (`FSavedSpawnedRuin`, `FSavedDoor`, `FSavedSwitch`, `FSavedTrashBin`, ...). So the game itself depends on stable placed-actor paths.
- **Which sublevels are loaded follows from saved state:** building levels (`FSavedGasStation`), `UGSSSaveGame.UnlockedMaps` / `MapsToUnload`, hidden decorations, and enabled DLCs. A client that loads the host save starts with the same set. Changes during a session are not synced yet.

## Classes

| Class | Kind | Role |
|---|---|---|
| `World` / `Level` `DemoMapka` (`/Game/DriveableCar_basic/Maps/DemoMapka`) | engine | Persistent level. Holds 94 `LevelStreamingAlwaysLoaded` and 458 `LevelStreamingDynamic` entries (editor-authored, names `_0` to `_469` with gaps). No `LevelStreamingVolume` or `WorldComposition` instance |
| `DemoMapka_C` | BP level script | `ReceiveBeginPlay`, `StartQuestLogicLevelBp`, `CreateUI`, intro sequence, decoration camera refs (`Camera_*`), debug keys (J, K, 0, +, -). Calls `GameplayStatics:LoadStreamLevel` / `UnloadStreamLevel` in its ubergraph |
| `AGSSWorldSettings` | native | Per-map settings: `MainMapDLC` (0x03A0), `BuildingUpgrades` (0x03C8), `SaveGameActor` (0x05E0), `PartyBallLevelName` (0x0530), `Sections`, camera lists |
| `AGSS2GameMode` | native | `InitManagers`. Holds soft classes and level names for DLC managers: `DLCJunkyardManagerLevelName` (0x0348), `DLCCinemaManagerLevelName` (0x0378), `DLCRVCampManagerLevelName` (0x03A8), and the spawned managers (`DLCAirstripManager` 0x03C8 ... `DLCShadyDealsManager` 0x03E8) |
| `UGSSGameInstance` | native | `LoadMaps`, `SaveMaps`, `CacheStreamingLevelsNames`, `CheckLevelsVisibility`, `DoesLevelFileExist`, `ConnectOtherLevelsToSaveSlot`, `SpawnEditedWall(..., MoveToLevel)`, `LoadWorldObjects`. Fields `MapsToInstantLoad` (0x0258), `CachedStreamingLevelsNames` (0x04C0), `bChangedMap` (0x01C3), DLC flags `bDLC*Enabled` (0x0458 to 0x045F), `DLCOwnershipData` (0x0480). Delegates `OnMapsLoaded`, `OnLoadGameProgressUpdated(..., LoadedMap, ...)` |
| `AInteractableActor` | native | Every upgradable building. `SetActorLevel`, `LoadMaps`, `UnloadMaps`, `PostLoadMapsEvent`; `MapsToLoad` (0x03D0), `MapsToUnload` (0x03E0), `LoadUUID` / `UnloadUUID` (latent action ids) |
| `UDA_SpecificBuildingUpgrade`, `FMapIndependentBuildingSublevels` | native data | Per building level: `SubLevelsToLoad`, `SubLevelsToUnload`, `UpgradeActions`. `UBiomsFunctionLibrary:GetRelevantUpgradeMaps` resolves them |
| `AUpgradeStationCamera` / `UpgradeDecorationCamera_BP_C` | native / BP | Expansion spots (`FUpgradingMap{Name, UnloadMapName, PathStations, RuinsToRemove}`): `UnblockMap`, `GetMapsToUnblock`, `DestroyRuin` |
| `ADecorationCamera` / `DecorationCamera_BP_C` | native / BP | 58 placed in `DemoMapka`. `LoadDecorationLevel(LevelName, UUID)`, `UnloadDecorationLevel`, `LoadEventDecorationLevel`, `UnloadCollidingLevels` |
| `AGSSGameState` | native | `UnlockedMaps` (0x08A0), `MapsToUnload` (0x08B0), `DecorationsHidden` (0x0908), `OnMapUnlocked(NameMap)` |
| `ULoadLevelGameAction`, `UUnLoadLevelGameAction` | native | Game actions with one `LevelName` (0x0040). Run through `ActionManagerSubsystem:HandleAction` |
| `UDLCManagerSubsystem` | native world subsystem | `IsDLCEnabled`, `ActivateDLC`, `DeactivateDLC`, `GetDeactivatedDLCs`; `DeactivatedDLCs` set (0x0040); `OnDLCActivationStateChanged` |
| `UGSSFunctionLibrary` | native | `IsDLCEnabled(WorldContext, DLCName)` (47 BP call sites), `GetStreamingLevelNameFromActor`, `GetAllActorsFromLevelMap(LevelStreaming)` |
| `DarkPortal_BP_C` | BP | Travel to another map: `ContinueJourney`, `LoadGameFromOtherMap`, `GameplayStatics:OpenLevel`. Cost from `ULevelTeleporterDataAsset.MoneyCostPerTargetMap` |
| `ARuinSpawner` / `RuinSpawner_BP_C`, `ARuins` | native / BP | 14 spawners placed in `Logic_Main`; `TrySpawnRuin` spawns a ruin at runtime; saved by path in `FSavedSpawnedRuin` |
| `DemoMapkaSaveGameActor_BP_C` | BP | Placed in `DemoMapka`. Holds the per-DLC save components (`SaveGameAirstripActor`, `SaveGameJunkyardActor`, ...) |
| `EDLCName` (`GSS2_enums.hpp`) | enum | `BASE`, `CUSTOMIZATION`, `PARTY_TIME`, `AIRSTRIP`, `PARADISE_ISLAND`, `SHADY_DEALS`, `JUNKYARD`, `DRIVEINCINEMA`, `RVCAMP` |

## Level list

Loaded in the full dump (station level 2, several DLCs). Actor counts are actors directly in each level.

| Group | Levels (package under `/Game/Maps/` unless noted) | Notes |
|---|---|---|
| Persistent | `DriveableCar_basic/Maps/DemoMapka` (668 actors) | Level script, decoration cameras, price boards, save actor, doors, runtime-spawned actors |
| Base world, always present *(hypothesis)* | `DriveableCar_basic/Maps/Lighting`, `Roads`, `Terrain`, `Vista_DemoMapka`; `Demo_map_Environment`, `Demo_map_GSS_Outside`, `Demo_Map_Player_Room`, `Foliage`, `Particles`, `Sounds`, `ParkingDecals`, `Sequencers/Sequencer_Main` | Scenery, cameras, cinematics |
| Logic | `Sublevels/Logic/Logic_Main` (754 actors), `LogicGarbages`, `ParkingGarbages` | `Logic_Main` holds the gameplay actors: `FuelStation_Bp_C`, `CashShop_BP_C`, `TrashBinSmall_In_C`, `WareHouse_C`, `Computer_C`, 456 `PathPoint_BP_C`, 31 `PathStation_BP_C`, `AISpawnPoint_BP_C`, `RuinSpawner_BP_C`, `UpgradeDecorationCamera_BP_C`, `RVCampParkingSpot` |
| Station building | `Sublevels/GasStation_Levels/GasStation_lvl1`, `_lvl1_Addon`, `_lvl1_2Addon`, `_lvl1_4_Addon`, `_lvl2`, `_lvl2_Addon`, `GasStation_Electrocity`, `RoofLevels/Roof_GableWood_Level_2` | Walls, windows, doors (`Customization_*_BP_C`), shop areas. The lower-level dump had `Roof_GableWood_Level_1` instead of `_Level_2` and no `_lvl2` levels |
| Other buildings | `Sublevels/Warehouse/Warehouse`, `Warehouse_lvl1`, `Warehouse_lvl1_Addon`, `Warehouse_lvl1_5_Addon`, `Warehouse_Concert`; `Garage_Levels/Garage_lvl0`; `CarWash_Levels/CarWash_ruined`, `CarWash_TrashSpawners`; `Toilets_Levels/Toilet_1`; `Parking_Levels/Parking_1`; `EmployeesCaravans`; `UpgradingStructures/UpgradingStructures` | `MagazineShelf_C` is in `Warehouse_lvl1`. The lower dump had `Warehouse_Concert_Addon` |
| Decorations and rewards | `Sublevels/Decoration/Decoration_*` (7 loaded), `PopularityAward/PopularityAward_1`, `_2`, `Minigolf/Minigolf`, `SandPiles` | Toggled by decoration cameras and popularity rewards |
| Story and events | `GSS_Prologue`, `Electricity_Broken`, `Sublevels/Underground/Undergound_Chamber` (383 actors), `Sublevels/Sandstorm/GSS_Sandstorm` | Prologue trash, sewer quest |
| DLC | `Junkyard`, `Sublevels/Junkyard/Junkyard_01` to `_03`; `/Game/DLC003_Airstrip/Airstrip_HangarRuins`; `/Game/Airstrip/Cine/Airstrip_Cine`; `/CollectibleItems/Collectibles` | DLC areas are sublevels of `DemoMapka`, some in plugin mount points |

Only 57 of the 552 streaming entries had a loaded level. The other entries are later building levels, other decorations, events and DLC areas *(hypothesis)*. 94 entries are `AlwaysLoaded`, more than the loaded levels, so some always-loaded entries probably point at DLC plugin content that isn't mounted *(hypothesis)*. The dump doesn't record each entry's package (`ULevelStreaming.WorldAsset`).

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `UWorld.StreamingLevels`, each `ULevelStreaming` should-be-loaded / visible flags | engine | **The real loaded set.** Must match on every machine | `LoadStreamLevel` / `UnloadStreamLevel`, native `AInteractableActor:LoadMaps` |
| `AGSSGameState.UnlockedMaps` (0x08A0), `MapsToUnload` (0x08B0) | `TArray<FName>` | Sublevels unlocked by expansions and rewards, and ones removed. Saved as `UGSSSaveGame.UnlockedMaps` / `MapsToUnload` | `UnblockMap`, popularity level-up, promotions |
| `AGSSGameState.DecorationsHidden` (0x0908) | `TArray<FName>` | Decoration levels the player hid. Saved | decoration camera |
| `FSavedGasStation.GasStationLevel`, `GarageLevel`, `MagazineLevel`, `CarWashLevel`, ...; `RoofLevelName` (0x50) | int32, FName | Building levels; sublevels follow from them via `FMapIndependentBuildingSublevels` | building upgrade |
| `AInteractableActor.CurrentActorLevel` (0x0368), `MapsToLoad` (0x03D0), `MapsToUnload` (0x03E0) | int32, `TArray<FName>` | Per building: current level and the sublevels it needs | `SetActorLevel` |
| `UDLCManagerSubsystem.DeactivatedDLCs` (0x0040); `UGSSSaveGame.EnabledDLCs`, `SavedDeactivatedDLCs`; `FSavedSlotStruct.ActivatedDLCs` | sets, arrays | DLCs active in this save. Owned is not the same as active: the PC can switch DLC sections off | `ActivateDLC` / `DeactivateDLC` (`PC_OpenCloseDLC_C`, `PC_OpenCloseSection_WBP_C`) |
| `UGSSGameInstance.bDLC*Enabled` (0x0458 to 0x045F), `DLCOwnershipData` | bool, array | Owned and mounted DLCs on this machine | startup, `DLCQueryFinished` |
| `FSavedSlotStruct.GameMapName`, `LevelName`, `ConnectedSaveSlotsForOtherLevels` | strings | Which persistent map the save is for, and save slots of other maps | map travel (`ConnectOtherLevelsToSaveSlot`) |

## Flow

Static only. Nothing here is traced.

### Map load
1. The menu calls `GameplayStatics:OpenLevel` with `DemoMapka` (see `docs/findings.md`). Always-loaded sublevels come in with the map.
2. `UGSSGameInstance:InitLoadGame` / `StartLoadingGame` then `LoadMaps` (N) loads the saved sublevel set. Progress goes out through `OnLoadGameProgressUpdated(CurrentProgress, MaxProgress, LoadedMap, LoadGameCompleted)`; the end fires `OnMapsLoaded`. `MapsToInstantLoad` probably skips the async wait for some levels *(hypothesis)*.
3. Each building runs `AInteractableActor:LoadGameBeginPlay` then `SetActorLevel(Level, bLoadedFromSaveGame=true, ...)` then `LoadMaps(true)` then `PostLoadMapsEvent` *(hypothesis on order)*.
4. `LoadWorldObjects`, `LoadWalls` (`SpawnEditedWall` into a given `ULevel`), `LoadShelves`, `LoadDecorations`, `LoadRuins` spawn the saved runtime actors. These get the unstable `_2147xxxxxx` names.

### Expansion and upgrade (in session)
- Building upgrade: `AInteractableActor:SetActorLevel` reads `UBiomsFunctionLibrary:GetRelevantUpgradeMaps` (building type, level) and fills `MapsToLoad` / `MapsToUnload`, then `LoadMaps` / `UnloadMaps`, `PerformUpgradeActions` (`UGameAction` list, may include `ULoadLevelGameAction`). Example from the two dumps: going from station level 1 to 2 swaps `Roof_GableWood_Level_1` for `Roof_GableWood_Level_2` and adds `GasStation_lvl2` and `GasStation_lvl2_Addon`.
- Expansion spot: `UpgradeDecorationCamera_BP_C` ubergraph calls `GameplayStatics:GetStreamingLevel`, `LoadStreamLevel`, `UnloadStreamLevel` for an `FUpgradingMap` (`Name`, `UnloadMapName`), and `GSSFunctionLibrary:GetAllActorsFromLevelMap`. `UpgradeDecorationCamera_BP_C:CanUnload` checks `LevelStreaming:IsLevelLoaded`.
- Popularity reward: `GSSGameState_BP_C` ubergraph on `OnHappyAngryPopularityLevelUp` reads `PopularityRewardsDataAsset.RewardPerLevel`; `MapsToUnlock` go through `LoadStreamLevel` and into `UnlockedMaps`, `MapsToRemove` through `UnloadStreamLevel` and into `MapsToUnload`.
- Decorations: `DecorationCamera_BP_C` ubergraph loads and unloads `DecorationMap.Name` levels and checks `LevelStreaming:IsLevelVisible`.
- Promotions: `Event_PromotionActivateParent_C:GetStreamingLevelToLoad` then `LoadStreamLevel` (`LevelNamesWithDelayInDays`).
- Others calling `LoadStreamLevel` / `UnloadStreamLevel`: `CashShop_BP_C` (register mesh level), `Player_AnimationManager_C`, `WBP_CampersStatus_C` (RV camp, `CamperStruct.EmployeeHomeLevelName`), `DemoMapka_C`. `GSSPlayerController_BP_C` calls `UnloadStreamLevelBySoftObjectPtr` with `ExitMap`.
- Native callers (`AInteractableActor:LoadMaps`, `UGSSGameInstance:LoadMaps`, `ADecorationCamera:LoadDecorationLevel`) don't show in bytecode; they may call the engine directly, which no UFunction hook sees.

### DLC content
- DLC areas are **sublevels of `DemoMapka`** (`Junkyard_01`, `Airstrip_HangarRuins`, ...) and DLC actors in `Logic_Main` (`RVCampParkingSpot`). DLC blueprints come from plugin mount points (`/DLC003_Airstrip/`, `/DLC006_CarJunkyard/`, `/DLC008_RVCamp/`, `/CollectibleItems/`) or `/Game/DLC00x_*`.
- DLC managers are spawned at runtime by `AGSS2GameMode:InitManagers` from soft classes, into a named level for Junkyard, Cinema and RV camp *(hypothesis)*. None was spawned in the full dump.
- Gameplay checks go through `GSSFunctionLibrary:IsDLCEnabled` (47 BP call sites, including `DemoMapka_C` and `DarkPortal_BP_C`).

### Map travel
`DarkPortal_BP_C:ContinueJourney` reads `ULevelTeleporterDataAsset.MoneyCostPerTargetMap`, calls `GSSPlayerState:SubtractMoney`, `GSSGameInstance:SaveGame`, `GSSGameInstance:ConnectOtherLevelsToSaveSlot`, then `LoadGameFromOtherMap` and `GameplayStatics:OpenLevel`. Each map has its own save slot; `UMoneyTransferEvent` moves money between them (`money.md`).

## Actor naming rules

| Kind | Example | Stable across machines? | How to name it |
|---|---|---|---|
| Placed in the persistent level | `.../DemoMapka.DemoMapka:PersistentLevel.FuelPriceBoard_BP_2` | yes | path (`EntityKind::Path`) |
| Placed in a sublevel | `.../Logic_Main.Logic_Main:PersistentLevel.CashShop_BP_2`, `.../Warehouse_lvl1.Warehouse_lvl1:PersistentLevel.MagazineShelf3` | yes, **while that sublevel is loaded** | path; may be unresolvable until the level loads |
| Spawned by the save on every machine | `SmallStandSoftDrinks_lvl1_C_2147xxxxxx`, `SnapPoint_Wall_C_*`, `Decoration_Hanger_C_*` | no | class path plus position (`EntityKind::Placed`) |
| Spawned by host-only logic | customers, cars, car parts (`Wheel_BP_C`, `FuelEnter_*`, `*_MaskBack_C`), `AIVehicleController_BP_C`, trash dropped at runtime | no, and absent on clients | id from the host (`CustomerSpawn` style) |
| Singletons spawned at start | `GlobalGameEventManager`, `ActionManager`, `DialogueManager`, `QuestChallengeManager`, `GSSAIManager_BP_C`, world subsystems | no (name), yes (one per world) | by class, never by name |

359 of the 4194 actors in the full dump had a `_2147xxxxxx` name: 356 in the `DemoMapka` persistent level, 3 in sublevels (AI controllers of placed pawns in `Logic_Main` and `Warehouse_Concert`). Runtime spawns land in the persistent level unless the spawner picks a level (`SpawnEditedWall`).

### Rules for `EntityRegistry`
- Path keys are only valid for actors with `RF_WasLoaded`. This is what `EntityRegistry::add` already checks.
- Never use a `_2147xxxxxx` name as a key. Code that sees such a name in a path must treat it as unstable.
- A path entity may live in a sublevel the client hasn't loaded yet. The 2 s retry covers async loading; it can't cover a level the client never loads (missing DLC, unsynced upgrade).
- The host rescans `k_shared_actor_classes` every 2 s, so actors in a sublevel loaded later (new building level, decoration) are registered and broadcast. When a sublevel unloads, its actors die and the host sends `EntityGone`; if the level comes back, the rescan registers its actors under new ids. Pending-kill actors are skipped.
- Clients keep ids of unloaded actors and rebind them by path once the level returns (`drop_dead` only unbinds on clients). An id for a sublevel the client hasn't streamed stays unresolved until level sync exists.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| **Level watcher**: compare the loaded and visible flags of `UWorld.StreamingLevels` every second | poll | **Host:** detect every load and unload, including native ones; broadcast `LevelState`. The registry's own 2 s rescan already covers new entities |
| `AInteractableActor:SetActorLevel` (N) | pre | **Client:** block outside save loading; the host's building level arrives as a message (building doc) |
| `AInteractableActor:LoadMaps` / `UnloadMaps` (N) | post | **Host:** tag the next `LevelState` with the building that caused it |
| `GameplayStatics:LoadStreamLevel` / `UnloadStreamLevel` | pre | **Client:** block when called from game logic (rewards, promotions, expansions); allow when the mod applies `LevelState`. Watch out for the save load, which must stay local |
| `AUpgradeStationCamera:UnblockMap` (N) | pre | **Client:** block; becomes a request to the host |
| `ADecorationCamera:LoadDecorationLevel` / `UnloadDecorationLevel` (N) | pre | **Client:** block; request to host |
| `ActionManagerSubsystem:HandleAction` (N) | pre | **Client:** already planned to block shared actions (`money.md`); this includes `ULoadLevelGameAction` / `UUnLoadLevelGameAction` |
| `DLCManagerSubsystem:ActivateDLC` / `DeactivateDLC` (N) | pre | **Client:** block; request to host. **Host:** post, broadcast |
| `DarkPortal_BP_C:ContinueJourney`, `GameplayStatics:OpenLevel` | pre | **Client:** block map travel during a session. **Host:** travel ends the session for now |
| `UGSSGameInstance:LoadMaps` (N), `OnMapsLoaded` | post | Both: the save's sublevels are in; safe point to register entities and send the first `LevelState` *(hypothesis: fires once per load)* |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Loaded sublevel set | **host** | Load and unload to match `LevelState`. Never stream levels from local game logic |
| Building upgrades and expansions (sublevels follow) | **host** | Send a request; apply the host's building level and level set |
| Decoration levels shown or hidden, `DecorationsHidden` | **host** | Request; apply |
| Popularity reward and promotion maps | **host** (they follow host popularity and the day) | Blocked locally |
| Active DLC sections (`DeactivatedDLCs`) | **host** | Apply the host set. A DLC the client doesn't own can't load; it shows the existing DLC mismatch warning and skips those entities |
| Runtime spawns with random or host-only results (ruins, trash, customers) | **host** | Receive them with host ids |
| Map travel (`DarkPortal_BP_C`) | **host** only, and only after the session can follow (later) | Blocked |

## Sync design (draft)

| Message | Dir | Channel | Fields |
|---|---|---|---|
| `LevelState` | H to C | reliable | `u16 count`, `count x {str package, u8 flags}` (bit 0 loaded, bit 1 visible). Full set on join, then changes only |
| `DlcState` | H to C | reliable | `u8 n`, `n x u8 EDLCName` deactivated on the host |
| `LevelRequest` | C to H | reliable | through `ActionRequest` (a new action id): `u8 kind` (unblock map, decoration show/hide), `str name`, `u32 entityNetId` |

Notes:
- Client apply: `GameplayStatics:LoadStreamLevel` / `UnloadStreamLevel` by package short name, with a guard flag so the client-side block lets it through. Entities in the level bind on the next registry retry.
- Join: the client already loads the host save, so `LevelState` on join should be a no-op. Logging every difference it finds is a cheap check that the save transfer covers the level set.
- Rescanning after a load must give actors the same ids on rejoin; ids only live for one session, so a fresh id per (re)load is fine.

## Randomness

- `DemoMapka_C:AddPartWithRandomSettings`: `KismetMathLibrary:RandomFloatInRange`, `KismetMathLibrary:RandomIntegerInRange` (junkyard car part stats). Reached from the level script's ubergraph, which also handles the debug keys and `GSSFunctionLibrary:GetDebugMode`; probably a debug cheat *(hypothesis)*.
- `Event_Sandstorm_C` ubergraph: `KismetMathLibrary:RandomIntegerInRange` (sandstorm event; belongs to `quests.md` / events, listed here because of the `GSS_Sandstorm` sublevel).
- `ARuinSpawner:TrySpawnRuin` (native) may pick randomly *(hypothesis; not in bytecode)*.
- No `RandomStream` use found in the world classes.

## Open questions / next traces

- [ ] **Trace: building upgrade.** On a save with enough money, upgrade the gas station on the PC (or an expansion spot). Watch `AInteractableActor:SetActorLevel`, `LoadMaps`, `UnloadMaps`, `PerformUpgradeActions`, `UBiomsFunctionLibrary:GetRelevantUpgradeMaps`, `GameplayStatics:LoadStreamLevel`, `AUpgradeStationCamera:UnblockMap`. Question: do the native loads go through `LoadStreamLevel` as a UFunction?
- [ ] **Trace: save load.** From the main menu, Continue a save. Watch `GSSGameInstance:InitLoadGame`, `LoadMaps`, `CheckLevelsVisibility`, `CacheStreamingLevelsNames`, `OnLoadGameProgressUpdated`, `OnMapsLoaded`, and every `LoadStreamLevel`. Gives the order of level loads and the point where all levels are in.
- [ ] **Trace: decoration camera.** Open decoration mode, buy or hide a landmark decoration. Watch `ADecorationCamera:LoadDecorationLevel`, `UnloadDecorationLevel`, `UnloadCollidingLevels`, `IsDecorationShown`.
- [ ] **Trace: popularity level-up.** Serve customers until a popularity level is reached. Watch `GSSGameState:UpdateHappyAngry`, the `OnHappyAngryPopularityLevelUp` handler, `LoadStreamLevel`, `OnMapUnlocked`.
- [ ] **Trace: DLC section toggle.** On the PC, close then reopen a DLC section. Watch `DLCManagerSubsystem:ActivateDLC` / `DeactivateDLC` and whether levels or managers spawn or unload.
- [ ] **Probe:** dump every `ULevelStreaming` in `UWorld.StreamingLevels` with its package name, class and loaded/visible state. This gives the full list of 552 entries, which entries are DLC, and whether always-loaded entries are skipped when a DLC is missing.
- [ ] Does a sublevel that unloads and loads again recreate its placed actors with the same path and fresh state? Expected yes (engine behaviour); placed trash or ruins may then come back unless the game hides them from the save.
- [ ] Two clients with different DLC sets: which host entities stay unbound? Check the registry's "not found locally" log line.
- [ ] Are the startup singleton names (`GlobalGameEventManager_2147481111`) the same on two machines? Expected no, as soon as anything else creates objects earlier.

## Sources

- Headers: `research/dumps/build-22000268-full/CXXHeaderDump/GSS2.hpp` (`AGSSWorldSettings`, `AGSS2GameMode`, `UGSSGameInstance`, `AInteractableActor`, `AGSSGameState`, `UGSSSaveGame`, `UDLCManagerSubsystem`), `GSS2_enums.hpp` (`EDLCName`), `DemoMapka.hpp`, `Logic_Main.hpp`
- Object dumps: `research/dumps/build-22000268-full/UE4SS_ObjectDump.txt` (World, Level, LevelStreaming objects and `:PersistentLevel.` actor paths), compared with `research/dumps/build-22000268/UE4SS_ObjectDump.txt`
- Bytecode: `research/dumps/build-22000268-full/bytecode/` (`DemoMapka_C`, `GSSGameState_BP_C`, `DecorationCamera_BP_C`, `UpgradeDecorationCamera_BP_C`, `Event_PromotionActivateParent_C`, `DarkPortal_BP_C`, `PC_OpenCloseDLC_C`, `WBP_CampersStatus_C`)
- Actor CSV: `research/dumps/build-22000268-full/*-ue4ss_actor_data.csv` has class, transform and meshes but no object names, so it can't tell placed from spawned actors
- Mod: `mod/GSSCoop/src/game/engine/EntityRegistry.cpp`, `mod/GSSCoop/src/game/SyncSystems.cpp`
