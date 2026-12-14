# Save system

> **Status:** syncing (joining loads the host's save, protocol 20, `game/session/WorldJoin`, the way F9 does, so a client needs no save of its own; clients' own saves are guarded, `game/session/ClientSaves`; F9 is blocked on joined clients, and clients go back to the main menu when they leave. The host saves right before sending its world, and only ever sends a save of the world it is in. A new game can be hosted from the menu or during its intro: world requests wait for the host's intro, and a joiner on the main menu watches the intro too (`core/session/IntroState`, `game/session/IntroWatch`, unverified in game). The host's own saves hold what clients changed: see "What the host's save holds"; a save made while a client carries something is followed by one more once it is put down, `SaveShare`, `core/session/SaveFollowUp`. A client gets its spot, its tools, its trunk cards and, after a drop or crash, the products it held back when it joins again, also in a later session of the host's save: see "Per-player records". The host plays in co-op worlds of its own, copies of a game save in `GSSCoop\worlds` that never touch the single-player slots: see "Co-op worlds"). Sources: dumps and bytecode, plus traces of three autosaves, F5, F9, a manual save and an overwrite, and Continue from the menu; the autosave cadence read from the save folder; delete and game start are not traced).
> **Sources:** dump build `research/dumps/build-22000268-full` (`CXXHeaderDump/GSS2.hpp`, `UHTHeaderDump/GSS2/Public/GSSGameInstance.h`, `bytecode/`), `research/traces/2026-12-01_pc-order-and-delivery.log` (94.237), `2026-12-01_patience-unserved.log` (215.006), `2026-12-02_save-f5.log`, `2026-12-02_load-f9.log`, `2026-12-02_save-manual-new-and-overwrite.log`, `2026-12-02_continue-from-menu.log`, `2026-12-02_fuel-order-tanker-pour.log` (116.381), the mod's `SaveShare`, `ClientSaves`, `WorldSave`, `SaveGuard`, `WorldJoin`, and every `docs/systems/*.md` "Implemented" section (for the audit of what the host's save holds). Menu widget offsets are in `ui.md` ("Save loading").
> **Needed by:** "Host saves before sending its world to a joiner", "Crash recovery of client saves makes Continue load a blank world", the Save, Load & Join-in-Progress list.

## Summary

The game keeps one world per save slot: a `UGSSSaveGame` written to `AutoSave<n>_DM.sav` or `GameSave_<n>_DM.sav`, plus an index of slots (`USaveSlot`, `SaveSlots.sav`) and per-profile stats and achievement files. Co-op already uses the save as its join snapshot: the host sends the newest save of the world it is in and the client loads it as a slot of its own, the way F9 loads a save (the menu's Continue is the fallback).
The save is single-player by design (one `FPlayerSave`: one position, one wallet, one inventory), so it can carry the shared world but never a client's own state.

Key findings:
- **Saving is native and synchronous (traced).** No Blueprint drives the autosave. Every traced save (three autosaves, F5, a new manual slot, an overwrite) fits in one frame: `AIHumanBase_BP_C:IsDennisClass_Helper` once per AI human (customers and delivery drivers), then one `GSSGameInstance_BP_C:OnSaveGameProgressUpdated_Event_0(CurrentProgress=1, MaxProgress=1, SaveGameCompleted=True)`, which shows `WBP_SaveInProgress_C`. `GSSGameInstance:SaveGame` shows up only when a Blueprint calls it (the save screen); autosaves and F5 reach it from C++.
- **Puppets end up in saves unless left out.** The saver collects every AI human, so a player's puppet (an `AIHumanBase_BP_C` child) was saved and came back as an idle NPC. `IsDennisClass_Helper` is the only per-character Blueprint call in a save; the graffiti NPC answers yes and is left out, and the mod makes puppets answer yes too (`PuppetManager::install`). After each load the mod also removes characters of a player-only look that aren't live puppets, matching the exact class: `FindAllOf` returns subclasses too, and every `Customer_NBM_*` derives from the bare `AIHuman_NBM_Male_BP_C` / `AIHuman_NBM_Female_BP_C` bodies, so a subclass match removed every saved customer and left their cars empty at the pumps and parking spots (logs 2026-12-03 22:44 onward: "removed 16 player character(s)", then "0 customers already on the map") *(hypothesis: that the saver skips a yes; check that a save made in a session no longer holds the puppet)*.
- **Every save writes a new numbered file.** F5 writes `AutoSave<n+1>_DM` and keeps the older ones. Overwriting a manual slot writes a new `GameSave_<n>_DM` and deletes the old file. `SaveSlots.sav`, `GSS_Stats_0.sav` and `AchievementProfile0.sav` are rewritten with every save.
- **The game calls `SaveGame` mid-session itself.** `WBP_ReportTool_C:PrepareSaves` calls `GSSGameInstance:SaveGame`, then `GSSGameInstance:GetPathToLatestSave`, then reads the file for the bug report, all in one function. So the file is expected on disk as soon as `SaveGame` returns.
- **`GameMapName` is the slot name** (the file stem, e.g. `AutoSave13_DM`), not a map. The map is `FSavedSlotStruct.LevelName`. An empty name means a new slot.
- **F9 and Continue load the newest save**: `GSSGameInstance:GetLastSaveGame`, then `GSSGameInstance:InitLoadGame(<newest slot>)`.
- **The slot list is read once and kept in memory** at `UGSSGameInstance.SaveSlots` (0x220). No Blueprint reloads it. `GSSGameInstance:TryRegenerateSaveSlots` (native, returns bool) has no Blueprint caller and is the best lead for reloading it.
- **The host's save already holds almost everything clients do** (audit below): every synced system applies a client's change to the host's own game objects (shelves, warehouse, wallet, tank, buildings, placed pieces, litter, bins, walls, doors, quests), and the native `Save*` parts read those objects. What it can't hold is what is still in a client's hands: a delivery pallet (its goods are in no inventory on the host until the drop) and products in hand or in the air (the host's copy floats where the client's hand is).
- **No hook runs before a save gathers its data.** Autosaves start natively; the only Blueprint calls inside a save are `IsDennisClass_Helper` per AI human (order against the other `Save*` parts unknown) and the progress event at the end. `AGSSGameState.OnGameSaveStarted` exists and `LiftBox_C` binds it (static), but nothing else does. So the mod can't put clients' things into the world just before a save; it saves again after.

## Classes

| Class | Kind | Role |
|---|---|---|
| `UGSSGameInstance` (BP children `GSSGameInstance_Parent_BP_C`, `GSSGameInstance_BP_C`) | native, BP | Owns saving and loading. `SaveGame(GameMapName, AutoSave)` returns bool. `InitLoadGame(USaveGame)` takes a slot name. Also `GetLastSaveGame` (returns `FSavedSlotStruct`), `GetPathToLatestSave(bRelative)`, `GetSaveSlotIndex(GameMapName)`, `DeleteSaveGame(SavedSlot)`, `TryRegenerateSaveSlots`, `ConnectOtherLevelsToSaveSlot`, `StartLoadingGame`, `FinishLoadingGame`, `IsAlreadyLoading`, `GetSaveGameVersion`, and about 40 `Save*` / `Load*` parts (`SavePlayer`, `SaveGameState`, `SaveNPCs`, `SaveShelves`, `SaveEmployees`, `SaveAchievementData`, ...). The BP child only handles the loading screen and the save toast |
| `UGSSSaveGame` | native `USaveGame` | One world (0x1330 bytes in memory, about 1.2 to 1.35 MB on disk). No slot name inside, so a file can be renamed or copied over another slot |
| `USaveSlot` | native `USaveGame` | `SaveSlots.sav`: `SavedSlotStruct` (array of `FSavedSlotStruct`) and `IDSlots`. Feeds the Continue button and the load screen |
| `FSavedSlotStruct` | struct (0xC8) | One row: `uID`, `IndexSlot`, `SaveSlotName` (display text), `GameMapName` (slot name), `RealTime`, `GameTime`, `ActivatedDLCs`, `LevelName` (map), `ConnectedSaveSlotsForOtherLevels` |
| `FPlayerSave` | struct (0x68) | The one player: `PlayerLocation`, `PlayerRotation`, `TotalMoney`, `Credits`, `ContractPoints`, `LastLoanVolcanoAngerIncrease`, `SavedInventory`, `TabEnabled` |
| `FGameStateSave` | struct (0x260) | Station state: shop catalogues and order presets, `TimeStruct`, quests, the magazine and parts inventories, popularity, station money totals, minigame records, lottery |
| `UGSSStatSave` | native `USaveGame` | `GSS_Stats_<id>.sav`: `PlayerId`, `Stats`, `EconomyProducts`, `FuelProduct`. Written by `UStatKeeper:SaveStats`, read by `UStatKeeper:LoadStats` |
| `UAchievementProfile` | native `USaveGame` | `AchievementProfile<id>.sav`: `AchievementsSaved`. Written by `AAchievementManager:SaveAchievementDataToFile`, read by `AAchievementManager:LoadAchievementDataFromFile` |
| `USaveGameInstanceSubsystem` | native game-instance subsystem | Holds `SaveGameDataActor` (0x30) |
| `ASaveGameDataActor` (BP child `DemoMapkaSaveGameActor_BP_C`) | native, BP | Holds `SaveGameComponents`. The BP adds one component per DLC: `SaveGameRVCampActor`, `SaveGameCinemaActor`, `SaveGameJunkyardActor`, `SaveGameAirstripActor`, `SaveGamePartyTimeActor`. The BP has no script |
| `USaveGameDLCActorComponent` and its children (`USaveGameAirstripActorComponent`, `USaveGameJunkyardActorComponent`, `USaveGameCinemaActorComponent`, `USaveGameRVCampActorComponent`, `USaveGamePartyTimeActorComponent`, `USaveGameParadiseActorComponent`) | native | Save and load each DLC's block of `UGSSSaveGame` (e.g. `USaveGameJunkyardActorComponent:SaveCarWrecks` / `LoadCarWrecks`) |
| `AGSS2GameMode` | native | `TimeToAutoSave` (0x2CC), the autosave timer *(hypothesis: countdown or interval)* |
| `UGameManagerLibrary` | native | `AutoSave(WorldContextObject, Quest, ForceSave)`. F5 calls it with `Quest=None, ForceSave=False` (traced). Maybe also called from quest code *(hypothesis)* |
| `AGSSGameState` | native | `OnGameSaveStarted` (0x340), `OnGameSaveCompleted` (0x350). Only `LiftBox_C` binds them |
| `WBP_SaveScreen_C`, `WBP_SaveSlot_C`, `ConfirmSaveLoad_WBP_C`, `WBP_SaveInProgress_C`, `MainMenuOverviewWidgetBP_C` | BP widgets | Save and load screen, one row per slot, the overwrite and delete dialog, the "saving" toast, the main menu (Continue) |
| `DarkPortal_BP_C`, `DarkPortal_WBP_C` | BP | Travel to another map (DLC levels): saves, links the slots, loads the other map's save |
| `WBP_ReportTool_C` | BP | Bug report: saves, then attaches the newest save |
| `SG_PhotosDataSaveGame_C` | BP `USaveGame` | Photo mode pictures (`BPFL_PhotoModeUtilities_C:SaveAllPhotos`). Unrelated to the world |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `SaveGames\SaveSlots.sav` | `USaveSlot` | Slot list (about 46 KB) | every save (traced: F5, manual) and delete |
| `SaveGames\AutoSave<n>_DM.sav` | `UGSSSaveGame` | Autosaves. The game keeps five: over the trace session `AutoSave9` to `13` were deleted as `14`, `17`, `18`, `19` and `20` were written. F5 added `AutoSave14`, and the old files were rotated out later | autosave, F5 |
| `SaveGames\GameSave_<n>_DM.sav` | `UGSSSaveGame` | Manual saves. Each save, overwrite included, takes a new `<n>`. The traced run went `AutoSave14`, `GameSave_15`, `GameSave_16`, and the next autosave was `AutoSave17`, so both kinds share one counter (likely `USaveSlot.IDSlots`) | pause menu Save |
| `SaveGames\GSS_Stats_<id>.sav`, `AchievementProfile<id>.sav` | `UGSSStatSave`, `UAchievementProfile` | Per profile. `<id>` is `0`, or the profile name plus a hash (`PlayerId`) | every save (traced: F5, manual; file times) |
| `UGSSGameInstance.SaveGameInstance` (0x218) | `UGSSSaveGame*` | The save being loaded or written | `InitLoadGame`, `SaveGame` |
| `UGSSGameInstance.SaveSlots` (0x220) | `USaveSlot*` | **The in-memory slot list.** Lives as long as the process | startup (native), `SaveGame`, `DeleteSaveGame` |
| `UGSSGameInstance.bIsGameLoading` (0x1A8) | bool | Set while a save is applied. Many BPs check it to skip spawning (`00_MaskBack_C`, `AI_Human_C`, `BTT_Drive_C`, `ProductsTruck_BP_C`, ...) | load start and end |
| `UGSSGameInstance.ConnectedSaveSlotsForOtherLevels` (0x1C8) | `TMap<FString, FString>` | Which slot holds each other map of this playthrough | `ConnectOtherLevelsToSaveSlot` |
| `UGSSGameInstance.SaveGameVersion` (0x2E0) | int32 | Save format version, checked on load (`GameVersionChanged`) | load |
| `UGSSGameInstance` delegates | | `OnLoadGameProgressUpdated` (0x2E8), `OnSaveGameProgressUpdated` (0x2F8), `OnStartGameLoad` (0x308), `OnFinishGameLoaded` (0x318), `OnMapsLoaded` (0x348) | |
| `UGSSSaveGame.PlayerSave` (0xE8) | `FPlayerSave` | The host's position, wallet (`TotalMoney` +0x18) and inventory (`SavedInventory` +0x28) | save |
| `UGSSSaveGame.GameStateSave` (0x150) | `FGameStateSave` | `TimeStruct` +0x100, `HappyAmount` +0x1E0, `PopularityLevel` +0x1E4, `CashMoney` +0x218 ... (see `money.md`, `time.md`) | save |
| `UGSSSaveGame.SavedAICharacters` (0xD8), `SavedMask` (0x600), `ComingVehicles` (0x5E8) | arrays | Customers and their cars, trunk loot, cars on the way. A loaded save brings back the host's customers, which the mod removes on clients (`CustomerReplicas`) | save |
| `UGSSSaveGame.SavedShelves` (0x610), `SavedTrashBin` (0x630), `SavedNewTrash` (0x810), `SavedEmployees` (0xBE8), `SaveAllPlayerOrders` (0xB70), `SavedEconomyData` (0xBF8), `TrafficManagerSave` (0x1020) | | Shop, trash, workers, orders, charts, fuel prices | save |
| `UGSSSaveGame.SavedQuest` (0x6D0) to `SavedQuestItemCollision` (0x738) | | Quests, objectives, unlocks | save |
| `UGSSSaveGame.EnabledDLCs` (0x38), `SavedDeactivatedDLCs` (0x12D8) | | DLCs the save needs. Read by `WBP_SaveSlot_C:Check DLCCompability` | save |
| `UGSSSaveGame.SavedAirstrip` (0x850), `SavedJunkyard` (0xD90), `SavedCinema` (0x1068), `SavedRVCamp` (0x11A0) | | DLC blocks, filled by the `USaveGame*ActorComponent`s | save |

## Flow

The tracer logs Blueprint calls and native `/Script/GSS2` UFunctions only, so engine calls such as `GameplayStatics:OpenLevel` and `LoadGameFromSlot` never appear; their absence below proves nothing.

### Autosave (seen in three traces)

1. Trigger: native, with no player action (`2026-12-02_fuel-order-tanker-pour.log` 116.381). Neither `GameManagerLibrary:AutoSave` nor `GSSGameInstance:SaveGame` shows up, so the timer calls into C++ directly. `AGSS2GameMode.TimeToAutoSave` is the likely timer *(hypothesis)*.
2. `GSSGameInstance:SaveGame(GameMapName, AutoSave=true)` (native, not visible as a UFunction call).
3. `AIHumanBase_BP_C:IsDennisClass_Helper` (S) once per AI human: 15 customers in the first two traces, 20 at 116.381 including `Delivery_NBM_v02_C` and `Delivery_NBM_Gasoline_C` (`SaveNPCs` or `SaveNPAIData` *(hypothesis)*).
4. `GSSGameInstance_BP_C:OnSaveGameProgressUpdated_Event_0(CurrentProgress=1, MaxProgress=1, SaveGameCompleted=True)` (S), once, then `WBP_SaveInProgress_C:Construct` (play animation, `Delay`, remove).

All of it has one timestamp (94.237 in `pc-order-and-delivery`, 215.006 in `patience-unserved`, 116.381 in `fuel-order-tanker-pour`), and the frame before is earlier. So there is one progress event per save, and the save doesn't spread over frames. The three come from different sessions, so they say nothing about the interval.

Cadence, from the save folder's file times over one evening of play (not a trace): `AutoSave14` at 20:55 (F5), then `17` at 21:01, `18` at 21:06, `19` at 21:10 and `20` at 21:14 (probably on quit). So about every 4 to 5 minutes of play, five autosaves kept, the oldest deleted, and the counter never resets.

### Quick save, F5 (traced)

`2026-12-02_save-f5.log`, all at 2.635:
1. `PlayerCharacter_BP_C:InpActEvt_F5_K2Node_InputKeyEvent_7` (S).
2. `GameManagerLibrary:AutoSave(WorldContextObject=<player>, Quest=None, ForceSave=False)` (N). `SaveGame` is not seen (native to native).
3. 15 `IsDennisClass_Helper`, then `OnSaveGameProgressUpdated_Event_0(1, 1, True)` and `WBP_SaveInProgress_C:Construct`.

On disk: a new `AutoSave14_DM.sav` next to the older autosaves (none deleted), and `SaveSlots.sav`, `GSS_Stats_0.sav` and `AchievementProfile0.sav` rewritten at the same time. F5 worked in a normal session, so it is not debug only.

### Manual save and overwrite (traced), delete (static)

`2026-12-02_save-manual-new-and-overwrite.log`:
1. 2.958 Pause menu Save: `WBP_SaveScreen_C:InitSaveLoad`, `CreateSaveSlots` (6 rows).
2. New slot, 13.564: `WBP_SaveScreen_C:BndEvt__EmptySlot_K2Node_ComponentBoundEvent_2_OnButtonClickedEvent__DelegateSignature`, then `GSSGameInstance:SaveGame(GameMapName="", AutoSave=False)` (N), the save and `OnSaveGameProgressUpdated_Event_0(1, 1, True)` in the same frame, then `WBP_SaveScreen_C:Refresh` and `CreateSaveSlots` (7 rows). File: `GameSave_15_DM.sav`.
3. Overwrite, 27.128: `WBP_SaveSlot_C:BndEvt__SaveActionButton_K2Node_ComponentBoundEvent_4_OnButtonClickedEvent__DelegateSignature`, then `WBP_SaveScreen_C:SpawnPopup` (`ConfirmSaveLoad_WBP_C`).
4. 40.093 Yes: `ConfirmSaveLoad_WBP_C:BndEvt__Yes_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature`, then `SaveGame(GameMapName=GameSave_15_DM, AutoSave=False)`, progress (1, 1, True), `CreateSaveSlots` (still 7 rows). On disk `GameSave_16_DM.sav` appeared and `GameSave_15_DM.sav` was gone. `DeleteSaveGame` did not show up, so `SaveGame` deletes the old file natively. `WBP_SaveInProgress_C:Construct` was not logged this time.

So an overwrite is a new numbered file plus a delete, not an in-place write. The list is rebuilt from `UGSSGameInstance.SaveSlots` in the same frame as `SaveGame`, which confirms that `SaveGame` updates the in-memory list before it returns. Delete is still static only: `ConfirmSaveLoad_WBP_C` calls `GSSGameInstance:DeleteSaveGame`, then `CreateSaveSlots`.

### Load a slot (static)

From `WBP_SaveSlot_C:ExecuteUbergraph_WBP_SaveSlot` and `DarkPortal_BP_C:ExecuteUbergraph_DarkPortal_BP`:
1. `GameplayStatics:LoadGameFromSlot(GameMapName)` to read `GSSSaveGame.EnabledDLCs` / `SaveGameVersion`; `WBP_SaveSlot_C:Check DLCCompability` against `SavedSlotStruct.ActivatedDLCs`.
2. `GSSGameInstance:InitLoadGame(USaveGame=<slot name>)`, then `GSSGameInstance_BP_C:ShowLoadScreen`.
3. `GameplayStatics:OpenLevel(LevelName)`. From the spike: `LevelName=DemoMapka`, `Options='DemoMapka'` (`findings.md`).
4. On the new map, native code applies the save: `bIsGameLoading`, `OnStartGameLoad`, the `Load*` parts, `OnLoadGameProgressUpdated`, `OnFinishGameLoaded(GameLoaded)` (bound by `GSSGameInstance_BP_C:OnFinishGameLoaded_Event_0`). The traced order is under Continue.

### Continue (traced)

`MainMenuOverviewWidgetBP_C:UpdateContinueButton`, then `ToggleContinueButton(bIsContinueButtonEnabled)`. The click runs `BndEvt__ContinueButton_K2Node_ComponentBoundEvent_1_OnClicked__DelegateSignature`. None of the widget's own functions were logged and its bytecode is not in `bytecode/`, but the native calls were. From `2026-12-02_continue-from-menu.log`:
1. 1.618 three `GSSGameInstance:GetLastSaveGame` while the menu sets up (probably `UpdateContinueButton`).
2. 2.617 the click: `GetLastSaveGame`, `GSSGameInstance:InitLoadGame(USaveGame=AutoSave13_DM)` (the newest slot), `VIPSubsystem:OnGameLoadingStarted`, `GetLastSaveGame` again. 2.636 `GSSGameInstance_BP_C:ShowLoadScreen`, `QuestSubsystem:OnGameLoadingStarted`.
3. 6.213 `GSSGameInstance:LoadMaps` every frame (muted after 3). 6.329 `OnLoadGameProgressUpdated_Event_0` on `ToiletDoor_BP1_C` and `UpgradeDecorationCamera_BP_C`.
4. 6.814 `InteractableActor:LoadGameBeginPlay` and `InteractableActor:SetActorLevel(Level=1, bLoadedFromSaveGame=True, bNewVersion=False)` on every `InteractableActor` (32 calls), then `GSSGameInstance_BP_C:OnFinishGameLoaded_Event_0` (hides the load screen), `InteractableActor:PostLoadMapsEvent` and `InteractableActor:LoadMaps`.

Click to loaded took about 4.2 s. **Continue reads the in-memory list** through `GetLastSaveGame`, which is why a list that names a moved file loads a blank world (crash card).

### Quick load, F9 (traced)

`2026-12-02_load-f9.log`, about a minute after the F5 trace:
1. 2.567 `PlayerCharacter_BP_C:InpActEvt_F9_K2Node_InputKeyEvent_8`, two `GetLastSaveGame`, `InitLoadGame(USaveGame=AutoSave14_DM)` (the newest, from F5), `VIPSubsystem:OnGameLoadingStarted`, `ShowLoadScreen`.
2. 5.554 `GetLastSaveGame` again. 5.570 the old world's actors end play and the map's actors begin play again: a full level reload.
3. 8.731 `OnLoadGameProgressUpdated_Event_0` on `ToiletDoor_BP1_C` and `UpgradeDecorationCamera_BP_C` (per frame, muted).
4. 9.034 `GSSGameInstance_BP_C:OnFinishGameLoaded_Event_0`, the per-actor `OnFinishGameLoaded` handlers and `InteractableActor:PostLoadMapsEvent`.

F9 worked in a normal session, so it is not debug only. `GSSFunctionLibrary:GetDebugMode` (in the player ubergraph's bytecode) never appeared, though it may be one of the baseline-muted functions. The mod's keys are F6 and F8; the old CoopProbe F9 bind collides with it.

### Map travel (static)

`DarkPortal_BP_C:ContinueJourney`: `GetLastSaveGame`, `SaveGame` (this map), `ConnectOtherLevelsToSaveSlot`, `GSSPlayerState:SubtractMoney` (fare from `LevelTeleporterDataAsset.MoneyCostPerTargetMap`), then `LoadGameFromOtherMap` or `StartNewJourney` (load path above). Out of scope for co-op for now.

### What the mod relies on today

- **Save folder:** `%LOCALAPPDATA%\GSS2\Saved\SaveGames`, or `Saved_<name>` when the game runs with `-saveddirsuffix=<name>` (read from the shipped exe: `FPaths::ProjectSavedDir` appends `_` and the suffix, keeping only letters, digits and `_`). `SaveGuard` reads the same flag, and `launch-two.ps1` uses it to keep the client's saves apart from the host's.
- **File names** (`SaveGuard`, `WorldSave`): world saves are `SaveSlots.sav`, `AutoSave*.sav` and `GameSave_*.sav`; the level is the part after the last `_` (`DM`). Stats and achievement files are left alone.
- **`SaveShare`** pre-hooks `GSSGameInstance:InitLoadGame` and reads its `USaveGame` FString to learn the loaded slot. At the next LoadMap that slot becomes the world's slot (`world_slot()`); a map load with no `InitLoadGame` before it (a new game) has none.
- **The host saves first:** on a world request it calls `GameManagerLibrary:AutoSave(<player>, None, ForceSave=False)` on `Default__GameManagerLibrary`, the same call F5 makes, which writes a new `AutoSave<n+1>` (so each join uses one of the five autosave files). Requests that arrive while it waits share the one save. It then sends the file once a world save newer than the call is on disk (checked every 0.2 s; file times are compared with 2 s of slack, as they come from a coarse clock), or after 5 s sends the newest one there is and logs it. The traced save finishes in the frame it starts, so the wait is normally one tick, and the hitch is the same as an autosave.
- **Which file the host sends:** the newest world file written since its map loaded, else the slot that world was loaded from. Nothing else: a new game that hasn't saved yet has no file of its own, and any older file is another world. With the save above that is the fresh autosave. If no file of this world turns up, the host saves once more with `ForceSave=True`, and only then answers `Reject` reason 7. An overwrite deletes the loaded slot's file, so the remembered slot can vanish mid-session; the newest-file rule still finds the replacement.
- **Where the client puts it:** as a slot of its own, named like the host's file when that is a plain world save (`AutoSave12_DM`; else `AutoSave1_<level>`), so `SaveGuard` covers it, and also over every other world save for the same level so the menu's Continue loads it too. `SaveSlots.sav` is not replaced.
- **Loading it (direct, like F9):** `GSSGameInstance:InitLoadGame(<slot>)`, `GSSGameInstance_BP_C:ShowLoadScreen(true, None)`, then 1 s later `GameplayStatics:OpenLevel(<host's level>, false)`. F9's own handler does the same with a 3 s delay (`PlayerCharacter_BP` ubergraph 25121 to 25542, then 301 to 545). Works from the menu and in game, with or without saves of the client's own. *(Unverified in game: that `InitLoadGame` takes a slot that is not in the in-memory slot list.)* The log line `loading the host's world from slot X (game loading flag: ...)` says whether the call set `bIsGameLoading` at once.
- **Fallback (Continue):** if the load calls are missing, `OpenLevel` fails, no LoadMap follows within 15 s, or the level comes up as a new game (the intro starts), the written files are put back and, if the player has a loadable save of its own, the host's bytes are written again and loaded through the menu's own Continue handler once `ContinueButton.bIsWidgetEnabled` is set (about 2 s after the menu opens). Without a save of its own the join fails with a message saying so. It falls back once.
- **SaveGuard works on files** because autosaves and F5 reach `SaveGame` from C++, which no UFunction hook sees. The traces confirm it: only the save screen's calls show `SaveGame`.
- **Size:** world files are about 1.3 MB; the transfer allows up to 64 MiB.

### Client save guard (mod)

- **Arm:** `ClientSaves::before_join` backs up the world saves. `write_host_world` backs them up too, writes the host's bytes over them and skips the restore at the next map load once, so that load reads the host's world.
- **Restore** puts the backup back and moves anything written since to `GSSCoop\set-aside\<time>`. It runs before every map load (`before_map_load`) and when a client leaves (`after_leave`, which arms again since the world in memory is still the host's). After it the game's slot list is read again; a player who never saved has no `SaveSlots.sav`, so the in-memory list is emptied instead (its rows could name co-op saves that were just set aside, which Continue would try to load).
- **LoadMap order** (`CoopController::on_load_map`, from the engine's LoadMap pre hook): clear cached UFunctions and failed spawns, forget the menu widgets, `WorldJoin::on_load_map(<map>)`, end any session, then `before_map_load`. The map comes from the load's URL.
- **Which load is the join's:** once the host's save is written (stages DirectLoad, Continue and Loading), any map but the menu counts as the join's load, even when the player clicked Continue before the mod did. Before this, a hand-clicked Continue used up the skipped restore, the join then timed out and put the player's saves back while the host's world was loaded, and later autosaves landed in the real save folder. A menu load after the join's load started (the player backed out mid-load) stops the join, and the saves go back in that same load.
- **Leaving:** a client no longer stays in the host's world after its session ends. Whether it left (Co-op tab, key) or the host went away, it is sent to the main menu, and the saves go back at that map load. F9 stays blocked from the leave until that load, because F9 reads the newest save (`GetLastSaveGame`, then `InitLoadGame`) before LoadMap, so an autosave of the host's world made after leaving could be read before the guard moves it aside. Leaving while the host's world is still loading doesn't open the menu; F9 stays blocked until the next map load there too.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `GSSGameInstance:InitLoadGame` | pre, call | Already used: remember the loaded slot (`SaveShare`). Fires for Continue and F9 too (traced). Called by `WorldJoin` to load the host's save directly |
| `GSSGameInstance_BP_C:ShowLoadScreen(bCondition, MapToOpen)` | call | `WorldJoin`: the loading screen for the direct load, `(true, None)` as F9 passes |
| `DemoMapka_C:ReceiveBeginPlay`, `DemoMapka_C:StartQuestLogicLevelBp`, `DemoMapka_C:CreateUI`, `GSSGameState_BP_C:StartGame`, `PlayerCharacter_BP_C:SetPlayerPosition__FinishedFunc` | pre/post | `IntroWatch`: the new-game intro's start, the end of its cutscene, the game starting 8 s later, and control coming back |
| `MainMenuOverviewWidgetBP_C:BndEvt__NewGameButton_K2Node_ComponentBoundEvent_2_OnClicked__DelegateSignature`, `MainMenuOverviewWidgetBP_C:OnMapSelected(MapToOpen)` | call, pre | **Host: new game** runs the menu's New Game button; the hook sees the map picked. A joiner starts its own new game with `OnMapSelected(/Game/DriveableCar_basic/Maps/DemoMapka)` |
| `GSSGameInstance_BP_C:OnSaveGameProgressUpdated_Event_0` | post | **Used** (`SaveShare`): every save, native ones too (traced: autosave, F5, manual), always `(1, 1, True)` once. The host checks what clients still held and saves again later if needed |
| `GSSGameInstance:SaveGame` | call | Not used: `AutoSave` below writes a new file without naming a slot. `GameMapName=""` makes a new slot; a slot name replaces that slot with a new file. Only BP-started saves reach a hook on it (traced) |
| `GameManagerLibrary:AutoSave` | call | Used: the host saves with it before serving a joiner (`SaveShare::save_now`) and after a save that missed what clients held. F5 passes `ForceSave=False` and writes a new `AutoSave<n+1>` (traced). What `ForceSave=true` changes is unknown |
| `GSSGameInstance:GetPathToLatestSave` | call | Host: the file to send, instead of guessing from file times |
| `GSSGameInstance_BP_C:OnFinishGameLoaded_Event_0` | post | Client: the host's world finished loading; `WorldJoin` could rejoin here instead of polling. Fires after every `InteractableActor:SetActorLevel(bLoadedFromSaveGame=True)` (traced) |
| `WBP_SaveSlot_C:LoadSlot`, `PlayerCharacter_BP_C:InpActEvt_F9_K2Node_InputKeyEvent_8`, `DarkPortal_BP_C:ContinueJourney` | pre | Client: block loading another save or travelling while joined. F9 is blocked while joined and from leaving until the next map load (`CoopController`) |
| `PlayerCharacter_BP_C:InpActEvt_F5_K2Node_InputKeyEvent_7`, `WBP_SaveScreen_C:BndEvt__EmptySlot_K2Node_ComponentBoundEvent_2_OnButtonClickedEvent__DelegateSignature`, `ConfirmSaveLoad_WBP_C:BndEvt__Yes_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature` | pre | Client: block F5 and manual saves while joined (the same dialog also confirms delete) |
| `GameplayStatics:LoadGameFromSlot` (`SaveSlots`, 0) or `GSSGameInstance:TryRegenerateSaveSlots` | call | Reload the slot list after `SaveGuard` restores files (card 2) |
| `MainMenuOverviewWidgetBP_C:UpdateContinueButton` | call | Refresh the Continue target after reloading the list |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| The world a joiner loads | host | Load the host's file as a slot, like F9 (done; Continue as the fallback) |
| When a new game's world may be sent | host (its intro) | Wait while the host's intro runs; watch an intro of its own first when joining from the menu |
| When the shared world is saved | host (autosave, manual, F5) | Their own saves are set aside by `SaveGuard`. Block manual save, F5 and F9 while joined. F9 reloads the newest file, which on a client leaves the shared world |
| Client autosave timer | client, natively | Let it run; the files go to `set-aside` (no hook reaches the native timer). Writing `AGSS2GameMode.TimeToAutoSave` could stop it *(untested)* |
| Player position, wallet, inventory in the save | host's player only (`FPlayerSave`) | The host keeps a record of each client's spot, tools, trunk cards and held items (`PlayerRecords`), writes a copy beside every save, and sends it back when that player returns; the client applies it. The wallet is shared |
| Shared things clients change | host's world, saved by the host | Pallets and items in their hands are saved once put down (follow-up save) |
| Stats and achievements (`GSS_Stats_*`, `AchievementProfile*`) | each machine | Not guarded, so a client keeps stats and achievements earned in co-op *(open: intended?)* |
| Random outcomes stored in the save | host (they were rolled before the save) | Loading the host's file gives the host's rolls (trunk loot, cars on the way) |

## Sync design (draft)

No new messages are needed for either card. The transfer stays `WorldBegin` / `WorldChunk` / `WorldAck` (`protocol.md`, "World").

### Host saves before sending (card "Host saves before sending its world to a joiner")

- **Can it be called mid-session?** Yes. The game does it itself from the pause menu, F5, the portal and the bug report, all while the world runs.
- **What `GameMapName` means:** the slot name, the file stem (`AutoSave13_DM`, `GameSave_5_DM`). Evidence: `ConfirmSaveLoad_WBP_C` and `DarkPortal_BP_C:ContinueJourney` pass `SavedSlotStruct.GameMapName`, `GetSaveSlotIndex(GameMapName)` looks a slot up by it, and the crash card's log shows Continue loading slot `AutoSave13_DM`.
- **Is it async?** No (traced). F5, a new slot and an overwrite each finish in the frame they start, with one progress event at 1.0, and `WBP_ReportTool_C:PrepareSaves` reads the file right after the call.
- **Done** (`SaveShare`, `CoopController::serve_world`), see "What the mod relies on today". The plan was: on `WorldRequested`, on the game thread, call `GameManagerLibrary:AutoSave(world, None, ForceSave)` (a new `AutoSave<n+1>`, so no manual slot is touched), then take `GetPathToLatestSave(false)` and serve it. F5 shows `ForceSave=False` saves at once in a normal session; `true` is untested. Never pass a slot name to `SaveGame`: that replaces the slot with a new file and deletes the old one. The save takes one frame, so the client's `k_answer_grace` (10 s) only has to cover the file read.

### New game and the intro (mod)

From bytecode (`research/extracted/TUTORIAL-SUMMARY.md`, "Intro (new game)"): a new game is `MainMenuOverviewWidgetBP_C:OnMapSelected(MapToOpen)`, which shows a loading screen and opens the level. With `GSSGameInstance.bIsGameLoading` false, `DemoMapka_C:ReceiveBeginPlay` plays `Intro_sequence` (55.5 s, can't be skipped), then `StartQuestLogicLevelBp` wakes the player up (input back about 6 s later) and `CreateUI` calls `GSSGameState_BP_C:StartGame` 8 s after the cutscene. Loading a save skips the intro. Nothing saves during it.
- **Telling a new game (`core::IntroState`, `IntroWatch`):** at the first tick with the player in a world, the world is a new game when no `InitLoadGame` came before this map load and `bIsGameLoading` is false. On DemoMapka the intro then counts as running until `CreateUI` or `StartGame`; elsewhere (DLC maps) there is no intro. `ReceiveBeginPlay` (usually before the hooks are found again) and `StartQuestLogicLevelBp` also start it, in case the first tick misses. If the end never comes, it is taken as over after 150 s (cutscene) or 30 s (wake-up). Log lines: `[intro] in DemoMapka: a new game`, `the new-game intro is playing`, `the intro cutscene ended after N s; the player wakes up`, `the intro is over and the game has started`.
- **Hosting:** **Host co-op**, **Host: new game** runs the menu's own New Game button (its confirm dialog when there are saves, then the map choice). Once a map is picked, hosting starts as soon as the new world is up, during the intro. F6 and the Co-op tab host during the intro as well.
- **World requests during the intro:** the host holds them and sends `WorldWait` (reason 1, an estimate of the seconds left, its level) at once and every 5 s, which also keeps the fetch from being dropped. 2 s after `StartGame` it saves (`GameManagerLibrary:AutoSave`) and sends that save. For 30 s after the intro ends a request first gets `WorldWait` reason 2 (a new game that just started), then the save.
- **Joiner:** a client on the main menu that gets either notice starts its own new game on the host's level (`OnMapSelected`), watches the intro, and asks for the host's world again once its intro is over. In game it just waits for the save (reason 1) or ignores the notice (reason 2). A client whose own intro is running when it joins (it started a new game, or accepted an invite during it) waits for the intro to end before asking. The download of a save never cuts an intro off: the load waits for it. The client gives up 15 s after the last notice, or 240 s after the first while no save bytes have come. Its other limits: no answer within the transport's connect timeout plus 10 s, and 20 s with no new save bytes. These live in `core/session/FetchTimers` (tested in `test_fetch_timers`, also over the lagged link of `test_world_lag`); `WorldJoin` asks it each tick and logs `could not load the host's world: <why>`. On the host, a fetch with no progress for 20 s is dropped; that clock starts again when the save is served, so the host's own save time doesn't count.

### Crash recovery and the slot list (card "Crash recovery of client saves makes Continue load a blank world")

- **What Continue picks:** `GetLastSaveGame`, then `InitLoadGame` of the newest slot (traced, `AutoSave13_DM`), both native and both from the in-memory list.
- **Where `SaveSlots.sav` is read:** no Blueprint loads it (`USaveSlot` never appears with `LoadGameFromSlot` in `bytecode/`), and `GSSGameInstance_BP_C:ReceiveInit` only touches sound and the loading screen. So native startup code loads it into `UGSSGameInstance.SaveSlots` *(hypothesis)*, once per process. `SaveGame` and `DeleteSaveGame` update that copy; nothing re-reads the file.
- **Fix used:** option 2. After every restore, `ClientSaves` calls `GameplayStatics:LoadGameFromSlot(SlotName="SaveSlots", UserIndex=0)` and stores the result in `UGSSGameInstance.SaveSlots` (`game/session/SaveSlotList`). The engine's generic PC save system ignores the user index. Not yet confirmed in game (card in Waiting for Test).
- **Only one holder:** `UGSSGameInstance.SaveSlots` is the only `USaveSlot*` in the dump (`GSS2.hpp`), and the save screens (`WBP_SaveScreen_C:CreateSaveSlots`, `DarkPortal_WBP_C:CreateSaveSlots`) read it from the game instance each time. So swapping the pointer is enough: the old list is collected, and the next `SaveGame` or `DeleteSaveGame` writes the reloaded list, not the stale one, over `SaveSlots.sav`.
- **Can it be reloaded?** Three options, in order of preference:
  1. Restore in the `ClientSaves` constructor, before the game instance starts (check what the deferral protects, e.g. a second running instance; `SaveGuard::held_by_other_instance` already covers that).
  2. After a restore, call `GameplayStatics:LoadGameFromSlot(SlotName="SaveSlots", UserIndex=0)` and store the result in `UGSSGameInstance.SaveSlots` (0x220), then `MainMenuOverviewWidgetBP_C:UpdateContinueButton`. The user index is a guess (the file has no suffix).
  3. `GSSGameInstance:TryRegenerateSaveSlots`: native, returns bool, no BP caller. The name suggests it rebuilds the list *(hypothesis; maybe from the files on disk)*.

### Host tools test save restore (mod)

The Host tools' "Restore test save" row (`SaveTools`, `CoopTools.cpp`) puts a `SaveGames_backup_*` folder back as `SaveGames` and loads it.

- **The bug it hit:** the copy was right, but Continue loaded `AutoSave19_DM`, the newest slot before the restore and no longer on disk. The game still had its startup copy of the slot list, so Joel landed in an empty world at the tutorial spawn. A later save would also have written that stale list over the restored `SaveSlots.sav`.
- **Now:** back up the current saves, end the session, go to the main menu, copy the backup over `SaveGames`, then in the same tick:
  1. Reload the slot list as above. If that fails, close the game after a toast (`KismetSystemLibrary:QuitGame`); the files are already in place, so the next start's Continue loads them.
  2. Read the reloaded rows (`USaveSlot.SavedSlotStruct`, rows of 0xC8 with `IndexSlot` 0x10, `GameMapName` 0x30, `RealTime` 0x40) and work out the expected slot (`platform::pick_restored_slot`: the newest row by `RealTime` whose file exists, else the newest world file by file time).
  3. Ask the game which slot Continue would load (`GSSGameInstance:GetLastSaveGame`, read `GameMapName` from the returned struct). If its file isn't on disk, close the game as in step 1. If it differs from the expected slot, a warning is logged and Continue's pick is used, since it is what the game itself loads.
  4. Run the menu's own Continue handler and check that `InitLoadGame` (`SaveShare`'s hook) got that slot.
- **Not used:** `GSSGameInstance:TryRegenerateSaveSlots`. It is private, native and has no Blueprint caller; it may rebuild the list from the files and write `SaveSlots.sav`, which would lose the restored list's order and names. Loading the file is the known engine path.
- **Not verified in game** yet: that `GetLastSaveGame` picks the newest row by `RealTime` (it may use `IndexSlot` or the last row), and that the Continue button is enabled when the old list was empty.

### What the host's save holds (audit, static)

How each synced system's client changes reach the host's world, and so its save. "Saved" means the change is made on a real game object on the host, which a native `Save*` part writes; whether those parts also pick up actors the mod spawned is the open point marked *(hypothesis)*.

| System | Client change on the host | In the host's save |
|---|---|---|
| Wallet (`MoneyShare`) | `MoneyDelta` applied to the host's `PlayerState` | saved (`FPlayerSave.TotalMoney`, `SavedInventory.money`) |
| Clock (`ClockShare`) | host-owned | saved |
| Shelves (`ShelfShare`) | `AddProduct` / `RemoveProduct` on the host's shelves | saved (`SavedShelves`) |
| Warehouse (`WarehouseShare`) | `AddSoftItem` / `RemoveSoftItem` on the host's inventory | saved |
| Fuel tank, valve, price (`FuelTankShare`, `FuelValve`, `FuelPriceShare`) | host's tank and board | saved |
| Products ordered by a client (`OrderForward`) | put into the host's `ProductsInventory`, truck class into `AIManager.ComingVehicles` | saved (`FGameStateSave.ProductsInventory`, `UGSSSaveGame.ComingVehicles`). The mod's 90 s fallback timer is not saved; after a reload the queued truck brings the goods |
| Fuel ordered by a client (`FuelOrderForward`) | host's pending fuel, tanker queued | saved (`FuelToDelivery`, `ComingVehicles`); the 90 s pour timer is not |
| Delivery pallet carried by a client (`DeliveryShare`) | goods leave the host's truck on the grant and reach its warehouse only on `PalletDone` or the carrier leaving | **missed** by a save in between (now followed by another save). Also lost when the host's session ended mid-carry (`stop` dropped the grant); **fixed**, see below |
| Products and trash in hand, dropped, thrown (`ItemShare`) | the host spawns its own copy (`ItemReplicas`) and moves it | dropped or thrown: saved where it lies *(hypothesis: `SaveItems` writes every product, mod-spawned copies included; `GSSGameState.Products` is native-only, no Blueprint touches it)*. In a client's hand or in the air: saved where the client's hand was, floating; **now followed by another save** once it lands |
| Placed shelves and decorations (`PlacementShare`) | the host spawns the same class at that transform | saved *(hypothesis, the open point in `building.md`: whether `SaveShelves` / `SaveDecorations` pick up a spawned copy)* |
| Trash and dirt (`LitterShare`), bins (`BinShare`), graffiti, wall paint (`WallPaintShare`) | host spawns or removes its own pieces, empties its bins, `LoadWallColor` on its walls | saved (`TrashItems`, `SavedNewTrash`, decals, `SavedTrashBin`, `SavedWalls`) *(hypothesis for spawned copies, as above)* |
| Buildings, bought maps, decoration buys (`BuildingShare`, `MapPurchases`) | the host runs the real upgrade or unlock | saved (`SavedGasStation`, `UnlockedMaps`) |
| Doors, levers, switches (`ToggleShare`) | the host flips its own | saved (`SavedDoors`, `SavedSwitches`) |
| Quests, mail (`QuestShare`, `MailShare`) | host-owned; client reports counted on the host | saved |
| Customers, checkout, fills (`CustomerShare`, `RemoteCheckout`) | host's customers; a client's result is paid on the host | saved. A checkout or fill still running is not: the customer keeps its basket and the save brings it back waiting |
| Trunk loot (`TrunkShare`) | the host empties its own trunk on the grant; money goes to the shared wallet | trunk and money saved. The items and cards go into the looting client's own inventories, which no save keeps *(hypothesis: if the player's `ItemInventory` is the warehouse, `WarehouseShare` brings the items to the host)* |
| Tools in hand (`ToolCarry`), the bag tool's fill, jerry can | each player's own | not saved for clients; the tool in hand and the can's fuel are kept per player (see below) |
| Players | puppets answer `IsDennisClass_Helper` and are left out | the host's position and inventory only |

Per-player state can't go into the save itself: `FPlayerSave` has room for one player. The host keeps it beside the save instead, see "Per-player records".

### Implemented: host save includes co-op state (`SaveShare`, `core/session/SaveFollowUp`)

- **Every finished save is noticed:** a post hook on `GSSGameInstance_BP_C:OnSaveGameProgressUpdated_Event_0` with `SaveGameCompleted = true` (one per save, autosaves and F5 included, traced) sets a flag; the next tick handles it.
- **What a save missed:** while hosting, the host asks every sync system what clients still hold that its world gets only later (`SyncSystem::unsaved`): `DeliveryShare` counts pallets granted and not yet dropped, `ItemShare` counts items held or moving (`core::ItemTable::unsettled`), except one in the host's own hands, which the game saves as in solo play. Log: `the game saved; nothing was left in clients' hands` or `the game saved while clients still had 1 delivery pallet, 2 items in hand or in the air; saving again once they put it down`.
- **Saving again:** once nothing has been in clients' hands for 2 s, the host saves the F5 way (`GameManagerLibrary:AutoSave`, the call the join uses), a new `AutoSave<n+1>`, which Continue loads as the newest. Log: `clients put everything down; saved again`, then the usual `the game saved; ...` line for that save. A save made meanwhile with nothing in flight (an autosave, the join's save) ends the wait. If the call fails it is tried again after 30 s.
- **Session end:** the host's `DeliveryShare::stop` now puts the goods of every pallet still carried into its warehouse (`the session ended while a client carried a pallet`, then `... went straight into the warehouse`); before, they were dropped. Items still moved by clients already fall by physics at the end (`ItemReplicas::clear(true)`). A follow-up save still waiting runs after the session ends too, as long as the world stays; a map load cancels it with `a map is loading before the save could be made again; ...`.
- **Not covered:** a save the host makes right before quitting or loading the menu while a client still carries something keeps the old state for those things, since there is no world left to save again. A manual save to a named slot is followed by an autosave, so that slot itself still lacks them; Continue loads the newer autosave.
- *Hypotheses:* that `SaveGameCompleted` fires after the data is gathered (the name and the single event say so), and the spawned-copy points in the table above.

### Implemented: per-player records (`core/session/PlayerRecord`, `game/session/PlayerRecords`, `platform/PlayerFiles`)

The host keeps one record per client and gives it back when that player joins this world again: after a lost connection or a crash, after leaving and joining again, or in a later session of a save of this world.

- **Who a player is:** a key the client sends in its Hello (`player_key`): its Steam id, or without Steam a hash of its player name with the top bit set (never a Steam id). The rejoin token still decides the player id (`RejoinTable`); the key decides the record. Two players in a session with the same key get no record for the second (logged).
- **What a record holds:** the player's name, its last pose (from its puppet's newest transform, so `[Sync] players` must be on), the key item in its hands (`ToolCarry`), every key item the host saw in its hands, the collectible cards the host granted it from trunks (`TrunkShare`, car and level trunks) and the placed cards it picked up (`CollectibleShare`, `collectibles.md`), added up per card class, the fuel in its jerry can (as its game reports it), and, for a dropped player only, the shared products it held (`ItemShare`, by id). Records are refreshed once a second for every player in the session and once more when it leaves. The host's own claims are all it uses: nothing the client says about what it owned is taken.
- **On a drop:** the record system runs first among the sync systems, so it takes the held products before `ItemShare` hands them to the host (they fall where the client's hand was, as before). Log: `kept player 2 (Joel)'s spot, 3 tool(s), 1 kind(s) of trunk card and 1 item(s) in its hands for when it comes back`.
- **The held slot:** when it runs out, is given to a new player in a full session, or is kicked, the host logs it (`ev::SlotReleased`): `player 2 (Joel) did not come back within 5 min; its held slot is free; the 1 item(s) it held stay where they fell`, `the session is full; gave the slot held for player 2 (Joel) to a new player`, `cleared the slot held for player 2 (Joel)`. The record stays (pose and tools); only the held products are dropped from it.
- **The jerry can's fuel:** a can has no fuel of its own. `AJerryCan` holds only `MaxFuel` (size 0x350, `GSS2.hpp`); it is spawned anew from the tool menu each time and destroyed when put away, and the fuel lives in `AGSSGameState.JerryCanFuel` (0x0A64), which the save keeps as `FGameStateSave.JerryCanFuel` (0x01D8). The pump fills it with `JerryCan:SetFuel(MaxFuel)` and pouring empties it with `SetFuel(0)` (`JerryCan_BP_C` ubergraph, offset 415), so it is either full or empty in practice *(hypothesis: the native `SetFuel` and `GetFuel` go through the game state; nothing else could hold it)*. Each client's game state is its own, so a client reads its `JerryCanFuel` once a second and sends it with action 197 (`f32 fuel`, 0 to 100000) when it changes by more than 0.01; the first report waits 3 s after the session starts and until a restore is applied, so the value its load brought is not sent over the kept one. The host keeps it in the record (`player 2 (Joel)'s jerry can holds 20.0 fuel`).
- **On a join:** the host looks the key up and sends `PlayerRestore` (7) right after the Welcome: the pose, the tool in hand, the tools, the cards, the can's fuel (`has_can_fuel`, `can_fuel`), and the held products that are still the host's (lying where they fell, not taken since). Log: `player 2 'Joel' gets back its spot, 3 tools, 2 trunk cards, the JerryCan_BP_C it held and 20.0 fuel in its jerry can` (with `from an earlier visit to this world` when it left on purpose before).
- **The client** (once its pawn is up and the save has loaded, for up to 30 s): moves the player there (`LocalPlayer::teleport`), adds every listed key item it lacks (`KeyItemGrant`, as a bought tool is given), sets its game state's `JerryCanFuel` to the kept fuel, adds each card class its `CollectiblesItemsInventory` lacks (`give_cards`, as a level trunk's loot is given; a class it has already is left, since the host's save may hold some), picks each product up again the way a click does (`Item:SimpleInteraction(Pawn)` on its copy, then the normal pickup report), and last takes the held tool out with `PlayerCharacter_BP_C:SpawnTool(slot)`, as the tool menu does, when its hands are still empty. Log: `the host kept this player's spot, 3 tool(s), 1 kind(s) of trunk card and 1 item(s) it held; giving them back`, then `back in the host's world where this player was: 0 of 3 tool(s) were missing and given back, 1 kind(s) of trunk card given back, the jerry can holds 20.0 fuel again; the JerryCan_BP_C it held is in its hands again`, or a warning listing what failed (`its hands were not free, so the JerryCan_BP_C it held stays in its tools`, `could not take the JerryCan_BP_C it held out of the tool menu (slot 7)`).
- **Which slot is which tool** (`core::tool_menu_slot`): `SpawnTool` runs `Spawn Tool Old` (ubergraph offset 21431 in `research/extracted/Game/Blueprints/PlayerCharacter_BP.bp.txt`), a switch on `ECircularMenuChoice` (`GSS2_enums.hpp` line 271) where each case loads and spawns one fixed class:

  | Slot | `ECircularMenuChoice` | Class spawned | Offset in `Spawn Tool Old` |
  |---|---|---|---|
  | 1 | `BROOM` | `Broom_BP_C` | 1250 |
  | 2 | `VACUUM_GUN` | `BP_VacuumGun_C` (DLC001) | 1727 |
  | 3 | `TRASH_BAG` | `BigTrashBag_BP_C` | 2557 |
  | 5 | `LOCKPICK` | `Picklock_C` | 4118 |
  | 6 | `DECAL_SPRAYING_TOOL` | `DecalSprayingTool_BP_C` (DLC001) | 4638 |
  | 7 | `JERRY_CAN` | `JerryCan_BP_C` | 5481 |
  | 8 | `HAMMER` | `Hammer_BP_C` (DLC001) | 5964 |
  | 9 | `PAINTBRUSH` | `PaintBrush_BP_C` | 6853 |
  | 11 | `COMMUNICATION_DEVICE` | `BP_CommunicationDevice_C` (DLC003, `IsDLCEnabled(6)`) | 7580 |
  | 12 | `CANNON` | `HandHeldCannon_BP_C` (DLC004, `IsDLCEnabled(7)`) | 8141 |
  | 15 | `WRENCH` | `BP_Wrench_C` (DLC006, `IsDLCEnabled(9)`) | 8927 |

  Slots 4 (`INVENTORY`), 10 (`HANDHELD_PC`), 13, 14 and 16 open a screen, 0 is the empty hand, and 17 to 20 do nothing in this build. Broom, bag, lock pick, jerry can and brush first check `ItemInventory:GetAmountOfItemSoftClass` for their class, so the key items are given back before the tool is taken out. Whatever is in the hand is put away first (`HandleOpeningOfToolMenu`: a key item is destroyed, a product dropped with `UseItem(Throw=true, 0)`), which is why the mod skips the tool when the hands are already full.
- **A crash** needs nothing on the client's side: the record is the host's, so the client's `rejoin.txt` only keeps the ticket. The client no longer keeps its own pose for the rejoin.
- **Beside the save:** after every finished save of the world (`OnSaveGameProgressUpdated_Event_0` with `SaveGameCompleted`, so autosaves, F5, manual saves and the join's and follow-up saves), the host writes the records to `SaveGames\GSSCoop\players\<slot>.txt`, `<slot>` being the newest world save on disk (the one just written; every save writes a new numbered file). It writes them whether a session runs or not, so records follow the world through solo saves too. Files whose `<slot>.sav` is gone (the game keeps five autosaves; an overwrite deletes the old manual file) are removed at the same time. Log (`[GSSCoop/saves]`): `kept the records of 2 player(s) beside AutoSave18_DM` (`; removed 1 for saves that are gone`).
- **Matching a save:** each map load reads the file named like the slot the world was loaded from (`SaveShare`'s `world_slot`, from `InitLoadGame`), so Continue, F9 and the load screen all get the records of exactly the save they load. A new game has none. When the host then starts hosting: `this world has records of 2 player(s) (Joel, Bob); they get them back when they join`. Item ids are never written: they only mean something in one session.
- **The file:** plain text, one block per player: `[player <key>]`, then `name=`, `pose=x y z pitch yaw roll`, `held=<class>`, one `tool=<class>` per tool and one `card=<class> <amount>` per card class and `can_fuel=<fuel>` once its game reported it. Unknown or broken lines are skipped. It is written to a `.tmp` and renamed, so a crash mid-write leaves the old file.
- **Clients never keep records:** a client that joined the world in memory clears the records it read (a file of its own could share the host's slot name) and never writes any.
- **Not yet:**
  - A delivery pallet a client carried isn't given back, on purpose: its goods go into the host's warehouse at the drop (`DeliveryShare::on_left`, `DeliveryHost::release_all`), which every player shares, so nothing is lost. Giving the pallet back would need all of: a `LiftBox_C` with those goods in the returning player's hands, but the game only builds one inside `SupBox_BP_C:SimpleInteraction` on a truck's crate (`orders.md`, flow at 96.455), and that truck has left by then; a host grant without a truck, while `DeliveryHost` keys every grant by its truck's id; and taking the goods back out of a warehouse that others may have used in the meantime (the warehouse would go negative or the pallet would come back short). Spawning a `LiftBox_C` by hand (deferred spawn, markers, `SetHandleActor`) is untraced.
  - A client with no kept fuel (its first visit, or a record from before this) keeps the fuel its load brought, which is the host's own can's.
  - Personal stats and achievements aren't in the record: each machine keeps its own in `GSS_Stats_<id>.sav` and `AchievementProfile<id>.sav` (written with every save, not guarded), so a client's are already kept on its own PC *(hypothesis: loading the host's world doesn't reset the client's `StatKeeper`)*.
  - The wallet is shared, so it has nothing per player to keep.
  - A save made right before the host quits while a client is in the session holds that client's record as of the last refresh (at most 1 s old).
  - A player's key can be claimed by another client that sends the same Steam id or name; it only gets that record's spot, tools and cards.
- *Unverified in game:* that writing `JerryCanFuel` is what the next can's `GetFuel` reads, `SpawnTool` called by the mod right after the join's load (the jerry can adds its status widget only when the HUD is up), the teleport right after the join's load, `SimpleInteraction` with no hit component on a lying product, whether the client's copy of a dropped product is there before the 30 s run out, and whether the host's save holds its own player's `CollectiblesItemsInventory` (if not, a client loading it starts with no cards and gets every kind back).

### Implemented: co-op worlds (`core/session/CoopWorld`, `platform/WorldFolders`, `game/session/CoopWorlds`)

The host plays co-op in worlds of their own, kept apart from the single-player saves. The game still does all the loading and saving; a co-op world is a folder that holds a copy of one game save.

- **Where:** `%LOCALAPPDATA%\GSS2\Saved\GSSCoop\worlds\<id>\`, `<id>` being the creation time (`20261213-195301`, with `-2`, `-3` if taken). Each folder holds `world.txt` (the metadata), `world.sav` (the newest save of the world, a plain `UGSSSaveGame` file) and `players.txt` (the per-player records, same format as above). `worlds\active.txt` names the world that is loaded right now; it is there only while one is.
- **`world.txt`:** plain `key=value` lines: `name=`, `map=` (the level, `DemoMapka`), `day=`, `money=`, one `player=` per player who ever played it, one `last_player=` per player of the last session, `created=` and `last_played=` (unix seconds), `imported_from=` (the slot it was copied from) and `slot=` (the game slot of its last save, which keeps the map suffix). Unknown or broken lines are skipped. Every file is written to a `.tmp` and renamed.
- **New world, new game:** the game's own New Game flow with its map choice. Once a map is picked the mod backs up the single-player saves (`SaveGuard`, the client save guard), makes the folder (named `Co-op world N`) and hosts the new game as before. A new game that never starts loading within 30 s drops the empty folder again.
- **New world, from a save:** lists the saves in the game's slot list (and any other `AutoSave*`/`GameSave_*` file), newest first, with the day and time read from `SaveSlots.sav` (`FSavedSlotStruct`: `GameTime.Days` 0x50, `LevelName` 0x68). The chosen `.sav` is copied into the new folder (the original is only read), with its records file from `SaveGames\GSSCoop\players\<slot>.txt` when there is one. Log: `made co-op world 'Co-op world 2' from AutoSave18_DM and its player records in <dir>; the original save is untouched`.
- **Hosting a world:** arms the guard, copies `world.sav` into `SaveGames` under a free slot name `AutoSave9001_<suffix>` upward (the file keeps its time), then loads it the F9 way: `InitLoadGame(slot)`, 1 s later `OpenLevel(<map>)`. If no map load follows within 15 s the guard puts everything back. At the map load the world becomes active and `ClientSaves` is told to keep this load (`keep_next_load`), so it does not restore the guard. Logs: `hosting co-op world 'NAME' (day 12, $4,310, last played by bellaouzo and Sam) from slot AutoSave9001_DM; your single-player saves are backed up and go back when you leave it`, then, once in the world, `co-op world 'NAME' is loaded; its saves go to <dir> and the single-player saves stay as they were`. Hosting then starts like any other Host click (invite or room code).
- **Saving:** every finished save (`OnSaveGameProgressUpdated_Event_0`, so autosaves, F5, sleeping, manual saves and the join's saves) copies the newest world file that changed since the guard was armed into `world.sav` and updates the metadata: day (`GSSGameState.TimeStruct.Days`), money (the wallet), the map, the players of the session and the time. Log: `saved co-op world 'NAME' (day 12, $4,310, last played by bellaouzo and Sam) (AutoSave9002_DM); the single-player slots are untouched`.
- **Records:** while a world is active `PlayerRecords` reads and writes the world's `players.txt` instead of the slot files (`kept the records of 2 player(s) in the co-op world`).
- **Leaving:** the next map load that is not a save of this world (the main menu, Continue, a single-player load, joining someone) ends the world: the newest save is taken in once more, `active.txt` goes and `ClientSaves` restores the guard as it does for a client, so the slot files are back as they were before hosting; the files the world wrote go to `GSSCoop\set-aside\<time>`. Log: `left co-op world 'NAME'; the single-player saves go back now`. F9 or the load screen on a save the world wrote stays in the world. F9 is skipped while the world has no save of its own in the game's slot list (it would load a single-player save).
- **Quitting or a crash:** the guard is not restored at quit (a late save after the restore would land unguarded). At the next start the guard's usual startup restore puts the single-player saves back, and `CoopWorlds` first takes the newest world save into the folder. Log: `the game closed while co-op world 'NAME' was loaded; kept its last save (AutoSave9002_DM) in its folder`. A second instance that holds the backup (the guard's pid check) is left alone.
- **Rename and delete:** rename writes `name=` only (`renamed co-op world 'A' to 'B'`). Delete removes only that world's folder, after a confirm page, and refuses the world that is loaded (`deleted co-op world 'NAME' (<dir>); the single-player saves are untouched`).
- **Clients** are unchanged: they still load the host's world into a guarded slot.
- **Set-aside folders:** each restore moves the saves written since the backup into a new `Saved\GSSCoop\set-aside\<time>` folder. At every start (`ClientSaves`' constructor) the newest 10 are kept and older ones deleted (`SaveGuard::prune_set_aside`); only folders named the way `restore()` names them (`20261213-195301`, `-2`, `-3`) are counted or touched. Log: `removed 2 old folder(s) of saves set aside after co-op from <dir>; the newest 10 stay`.
- **Quitting from inside a world:** the world's files stay in `SaveGames` only until the next start's first map load (the main menu): `CoopWorlds`' constructor first copies the newest of them into the world's folder and clears `active.txt`, then that map load's `ClientSaves::before_map_load` restores the guard, which moves them to `set-aside` and puts the single-player saves back before any save can be loaded. Nothing more was needed.
- **Not yet:** the day is shown as the game stores it (0 or 1 based is unchecked).
- *Unverified in game:* `InitLoadGame` of an `AutoSave9001_*` slot the in-memory slot list doesn't know (the client join does the same with other names), the day and money values read, and that the game's autosave numbering continues after `AutoSave9001`.

## Randomness

No `KismetMathLibrary:Random*` or `RandomStream` calls in the save-related Blueprints (`GSSGameInstance_BP_C`, `WBP_SaveSlot_C`, `WBP_SaveScreen_C`, `ConfirmSaveLoad_WBP_C`, `DarkPortal_BP_C`, `WBP_SaveInProgress_C`, `WBP_ReportTool_C`, `DemoMapkaSaveGameActor_BP_C`). The save stores rolled results (`SavedMask`, `ComingVehicles`, the Airstrip `FSavedRandomDialoguesManager`), so a loaded save replays the host's rolls instead of making new ones. Native `Load*` code was not checked for rolls (for example the Airstrip planes' `Random*Randoms`).

## Open questions / next traces

- [ ] **Trace:** autosave timer. About every 4 to 5 minutes, five kept, oldest deleted (save folder times, see Flow). Still open: whether the save on quit is real, and how the timer works. Play 20 minutes or more without saving, with GSSTracer on. Watch `GSSGameInstance_BP_C:OnSaveGameProgressUpdated_Event_0`, `GameManagerLibrary:AutoSave`, and poll `AGSS2GameMode.TimeToAutoSave` once a second to see whether it counts down or stays constant. Note each new `AutoSave<n>` file and whether an old one is deleted. So far: arguments always `(1, 1, True)`, and `AutoSave` not visible for them.
- [x] **Trace:** manual save and overwrite. New slot is `SaveGame(GameMapName="", AutoSave=False)`; overwrite is the confirm popup, then `SaveGame(GameMapName=<old slot>)`, which writes a new numbered file and deletes the old one; one progress event at 1.0 in the same frame.
- [ ] **Trace:** delete a manual slot. Watch `GSSGameInstance:DeleteSaveGame`, `WBP_SaveScreen_C:CreateSaveSlots`, and whether `SaveSlots.sav` is rewritten.
- [x] **Trace:** F5 then F9. F5 is `GameManagerLibrary:AutoSave(Quest=None, ForceSave=False)` writing a new `AutoSave<n+1>`; F9 is `GetLastSaveGame`, then `InitLoadGame(<newest>)` and a full level reload. Both work outside debug mode.
- [x] **Trace:** Continue from the main menu. `GetLastSaveGame`, then `InitLoadGame(<newest>)`, `LoadMaps`, then `SetActorLevel(bLoadedFromSaveGame=True)` on every `InteractableActor` and `OnFinishGameLoaded_Event_0`.
- [ ] **Dump:** run `scripts/dump-game.ps1 -Full` at the main menu so `MainMenuOverviewWidgetBP_C` gets bytecode (the Continue trace logged none of its own functions).
- [ ] **Trace:** game start. From launch to the main menu, watch `GameplayStatics:LoadGameFromSlot` and `GSSGameInstance:TryRegenerateSaveSlots` to find when `SaveSlots.sav` is read. Then test reload option 2 or 3: move the newest autosave out of the folder, reload, and check what Continue picks.
- [ ] **Trace:** finish a quest step. Watch `GameManagerLibrary:AutoSave` and `OnSaveGameProgressUpdated_Event_0` to see whether quests trigger autosaves. One data point: the garage upgrade in `2026-12-02_workshop-restore-upgrade.log` finished a quest (`ObjectiveBase:FinishObjective`, `QuestSubsystem:OnQuestFinishedInternal` at 25.967) with no save, but other quests may differ.
- [ ] Does `SaveGame(..., AutoSave=true)` ignore `GameMapName` and number its own file? Partly answered: `AutoSave` numbers its own file, and a named manual `SaveGame` replaces the slot with a new number. A named call with `AutoSave=true` is not traced.
- [ ] What does `AutoSave(ForceSave=False)` skip? If it refuses in some state (a game option, a cutscene), joiners wait 5 s and get the last save. `ForceSave=true` is untested.
- [ ] **Test:** does a save hold copies the mod spawned? Client drops a product and places a shelf, host saves, everyone quits, host loads solo: both should be there. If not, the host's copies need registering where `SaveItems` / `SaveShelves` look (`GSSGameState.Products`, `PlaceableActors`).
- [ ] Per-player data: see "Per-player records", "Not yet".
- [ ] Is a host save safe while a client holds a lock or a customer is mid-checkout? The host's own autosave already runs mid-session, and the join save is the same call. The save captures in-progress tasks; the joiner loads them and the mod then removes its own customers.
- [ ] Should `SaveGuard` also guard `GSS_Stats_*` and `AchievementProfile*`? New fact: they are rewritten with every save (F5 and manual traced), so a client writes them on each of its own autosaves during co-op. The design decision is still open.
- [ ] Can the slot list's DLC data trip `Check DLCCompability` when the host file needs DLCs that the client's own slot row doesn't list?

## Sources

- Traces: `research/traces/2026-12-01_pc-order-and-delivery.log` (94.237), `2026-12-01_patience-unserved.log` (215.006), `2026-12-02_fuel-order-tanker-pour.log` (autosave 116.381), `2026-12-02_save-f5.log` (2.635), `2026-12-02_load-f9.log` (2.567 to 9.034), `2026-12-02_save-manual-new-and-overwrite.log` (new slot 13.564, overwrite 27.128 to 40.093), `2026-12-02_continue-from-menu.log` (1.618 to 6.986), `2026-12-02_workshop-restore-upgrade.log` (quest finish 25.967, no save). All 2026-12-02 traces are solo runs from the `AutoSave13` save (day 9); file names on disk were noted by hand.
- Headers: `research/dumps/build-22000268-full/CXXHeaderDump/GSS2.hpp` (`UGSSGameInstance`, `UGSSSaveGame`, `USaveSlot`, `FSavedSlotStruct`, `FPlayerSave`, `FGameStateSave`, `UGSSStatSave`, `UAchievementProfile`, `AAchievementManager`, `USaveGame*ActorComponent`, `AGSS2GameMode`, `UGameManagerLibrary`), `GSSGameInstance_BP.hpp`, `DemoMapkaSaveGameActor_BP.hpp`, `MainMenuOverviewWidgetBP.hpp`; `UHTHeaderDump/GSS2/Public/GSSGameInstance.h` (return types).
- Bytecode: `GSSGameInstance_BP_C`, `PlayerCharacter_BP_C`, `WBP_SaveSlot_C`, `WBP_SaveScreen_C`, `ConfirmSaveLoad_WBP_C`, `DarkPortal_BP_C`, `WBP_ReportTool_C`, `WBP_SaveInProgress_C`, `BPFL_PhotoModeUtilities_C`.
- Mod: `mod/GSSCoop/src/game/session/SaveShare.*`, `ClientSaves.*`, `WorldJoin.*`, `platform/WorldSave.*`, `platform/SaveGuard.*`; `docs/protocol.md` ("World").
