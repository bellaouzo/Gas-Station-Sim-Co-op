# Quests, events and the tutorial

> **Status:** mapped (static: dumps and bytecode; quest progress not traced yet). Existing traces only show the stat, challenge and achievement calls and the hourly event tick. Quest line sync, mail (read state and the host's list) and timed challenges are implemented (see "Implemented: quest lines", "Implemented: mail" and "Implemented: challenges"); events and unlock state are not.
> **Sources:** dump build `research/dumps/build-22000268-full` (`CXXHeaderDump/GSS2.hpp`, `GSS2_enums.hpp`, `EOSManagers.hpp`, `bytecode/`), `research/traces/2026-12-01_fuel-up-with-payment.log`, `2026-12-01_register-checkout.log`, `2026-12-01_midnight-day-rollover.log`, `2026-12-01_shelf-restock_warehouse-and-hand.log`, the mod's `ClientAuthority`.
> **Needed by:** the sync cards in the Trello list Quests, Progression & Achievements; the thief and new-employee rules in `ClientAuthority`; the RNG audit (`rng.md`).

## Summary

Covers the quest lines and their objectives (the "Current Tasks" panel), timed challenges, the random station events (thief, new employee offers, bus, Denis, sandstorm), popularity levels, the tutorial popups, the stats that feed all of these, and achievements.
In co-op the station has one quest line, one set of unlocks and one event schedule, so the host must own them. Clients show the host's quest and progress, forward the player actions that only happen on their machine, and never roll events. Stats and achievements are per player and stay local.

Key findings:
- **There are two quest systems.** The old one is `UGSSQuest` (`GSSQuest_Base_C`, `AGSSGameState.QuestActive`, `Modular_Quest_C` widget). The live one is `UQuestSubsystem` (world subsystem) with data assets `UQuestLineBase` (quests in order), `UQuestBase` (objectives in order) and `UObjectiveBase` objects. `UGSSGameInstance:TranslateOldQuestToNew` converts old saves. The old system still matters for one thing: `GSSGameState_BP_C:CheckEvents` schedules random events from `AGSSGameState.FinishedGSSQuestsSoft` and `GSSQuest_Base_C.EventsTimer`.
- **Objective progress is native and event driven.** Each objective class listens to one `UGlobalEventSubsystem` delegate (`UFuelCarsObjective:OnCustomerCarFueled`, `UBuyObjective:OnPlayerBought`, `UUpgradeBuildingObjective:OnBuildingUpgraded`, `UInteractionObjective:OnInteraction`, ...). No Blueprint calls `AddObjectiveProgress`, `FinishObjective` or `ActionManagerSubsystem:HandleAction`. Some of these delegates are fired by player-side code (`PickUpItem_Base_C`, `PC_DecorationBase_WBP_C`), so a client's action would only advance the client's own copy of the quest.
- **Objectives carry game actions.** `UObjectiveBase.StartActions` / `FinishActions` are `UGameAction` lists (add money, spawn event, unlock UI, send mail, start a quest line). If a client runs them too, rewards are doubled: a client `UAddMoneyGameAction` would reach the host as a `MoneyDelta` (`money.md`).
- **Stats live on the player character.** `AGSSPlayerCharacter.StatKeeper` (0x08E8) holds `FGSSStatHolder` pairs (`EGSS_Stat`, 28 values). It is saved per profile in `GSS_Stats_<id>.sav` (`save.md`). `StatKeeper:AddValue` feeds `QuestChallengeManager:StatUpdated` (challenges) and the achievement manager in the same call.
- **The thief's loot is rolled inside a widget.** `Event_Thief_C` rolls on the hour and opens a widget. `WBP_MagazineThief_C:StealProducts` rolls again (`RandomIntegerInRange`) and removes items from `GSSPlayerState.ItemInventory` (the warehouse). The event holds one `PlayerController`, so on the host it only ever targets the host's player *(hypothesis)*.

## Classes

| Class | Kind | Role |
|---|---|---|
| `UQuestSubsystem` | native world subsystem | **Quest state.** `ActiveQuestLines`, `FinishedObjectives`. Queries `HasQuestBeenCompleted`, `HasObjectiveBeenCompleted`, `IsQuestCurrentlyFollowed`, `IsObjectiveCurrentlyFollowed`, `GetFollowedQuestLine`, `GetActiveObjective`. Changes `FollowQuestLine`, `FollowNextQuestLine`, `TryToSetCurrentQuestLine`, `TryStartRetroactiveQuestLine`, internal `OnQuestStartedInternal` / `OnQuestFinishedInternal` / `OnObjectiveStartedInternal` / `OnObjectiveFinishedInternal`, `OnQuestsLoadedFromSave`, `Debug_SkipQuest`. Delegates `OnQuestLineStarted/Finished`, `OnQuestStarted/Finished`, `OnObjectiveStarted/Finished`, `OnCountableObjectiveProgressUpdated(Objective, CurrentValue, bShowAnim)`, `OnNewQuestLineFollowed` |
| `UQuestLineBase`, `UQuestBase` | native data assets | `QuestOrder` (quests), `RetroactiveQuestOrder`, `RelatedDLC`; `ObjectiveOrder` (objective classes), `QuestName`, `QuestTip` |
| `UActiveQuestLine` | native | One running line: `ActiveQuestLineData`, `ActiveQuestData`, `ActiveObjective`, `bIsQuestLineFollowed` |
| `UObjectiveBase`, `UCountableObjectiveBase` | native | `StartObjective(World, bWasLoadedFromSave)`, `FinishObjective`, `ExternallyTriggeredEvent`, `Debug_FinishObjective`; countable adds `CurrentProgress` / `MaxProgress`, `AddObjectiveProgress(Added, bShowUpdateAnim)`, `SetObjectiveProgress`, `SetObjectiveMaxProgress` |
| Objective subclasses | native (BP children per quest) | `UFuelCarsObjective`, `UBuyObjective`, `UCharacterTasksFinishedObjective` (`OnAITaskFinished`), `UGainRatingObjective`, `UClearSmallTrashObjective`, `UThrowBigTrashObjective`, `UEmptyTrashContainerObjective`, `UUpgradeBuildingObjective`, `UInteractionObjective`, `UPhoneCallObjective`, `UOpenMailObjective`, `UFinishGameActivityObjective`, `UEnterQuestZoneObjective`, `UEnterVehicleObjective`, `UWaitObjective`, `UChallengeObjective`, ... Example: `MainGame_Q_46_O_01_BuyGarage_C` (child of `UUpgradeBuildingObjective`) is "Buy a workshop from main PC tab" |
| `UGlobalEventSubsystem` | native world subsystem | About 90 delegates that objectives listen to: `OnCustomerCarFueled`, `OnPlayerBought`, `OnBuildingUpgraded`, `OnPlayerInteraction`, `OnMailOpened`, `OnAITaskFinished`, `OnGameActivityFinished`, `OnTrashBinEmptied`, `OnTutorialFinished`, `OnDialogRequestFinishActiveObjective`, ... |
| `UActionManagerSubsystem` | native world subsystem | Runs `UGameAction`s: `HandleAction(GameAction, Instigator)`, `FinishActiveQuest`, `FireActiveQuestExternalEvent`, dialogue actions, `TriggerRandomNPCDialogue`. **Unlock state**: `UnlockableUIStates`, `UnlockableGameplayStuffStates`, set by `SetUnlockableUIPartState`, `SetUnlockableGameplayStuffState`, `SetUnlockableUIUnlocked`; read all the time by UI (`IsGameplayStuffUnlocked`, `GetUnlockableUIState`: 35 and 33 calls in traces) |
| `UGameAction` children | native | `UAddMoneyGameAction`, `USpawnEventGameAction` (`Event`, `bEnableEvent`), `UDespawnEventGameAction`, `UStartNewQuestLineGameAction`, `USendEmailGameAction`, `UUnlockItemGameAction`, `ULockUnlockGameplayStufGameAction`, `USetUnlockableUIStateGameAction`, `USpawnObjectiveMarkerGameAction`, `UCreateNotificationGameAction`, `ULoadLevelGameAction`, `UPlayLevelSequanceGameAction`, ... |
| `AQuestChallengeManager` | native actor | Timed challenges (`FQuestChallenge`: `ChallengeType` (`EGSS_Stat`), `AmountNeeded`, `TimeToFinish`, `ActiveAmount`, `HappyAmountAwardOnComplete`). `StatUpdated(Stat, Value)`, `StartChallenge`, `StartObjectiveChallenges`, `StartPostGameChallenge`, `FinishPostGameChallenge`, `ActivatePostGameChallenges`, `ResetTimeUntilChallenge`. Tuning in `UPostGameChallengesDataAsset` (`Min/MaxTimeBetweenPostGameChallenges`). UI `WBP_ChallangeMaster_C` |
| `UStatKeeper` | native component on `AGSSPlayerCharacter` | `AddValue(Stat, Added)`, `GetValue`, `SaveStats` / `LoadStats` (`UGSSStatSave`, keyed by `PlayerId`). `GSSFunctionLibrary:GetStatKeeper(WorldContext)` |
| `AAchievementManager` / `AGSSAchievementManager` / `AchievementManager_BP_C` | native, BP | `NativeHandleAchievement(Name)`, `HandleAchievement`, `HandleStatAchievement(Stat, Value)`, `RetroactiveAchievementCheck`, `SaveAchievementDataToFile` (`UAchievementProfile`). The BP's `WriteAchievementToOnlineSubsystem` calls `EOSAchievmentsSubsystem:UnlockAchievmentsForLocalPlayer`. Rows in `FAchievementRow` (`EAchievementType` `CUSTOM` or `STAT`) |
| `URenownSubsystem`, `URenownType` children | native | Popularity and DLC reputations. `HandleRenownChange(Amount, Instigator, SourceOfRenown, Reason)`, `GetRenownByClass`. `URenownPopularity` (`BP_RenownPopularity_C`) has `RenownLevel` (the HUD "Lvl"). `URenownTidalWave` is time based with volcano chances (Chunchumanchu DLC) |
| `UFameManager` | native component on `AJunkyardManager` | Junkyard DLC fame: `AddExperience`, `CurrentFameLevel`, `OnNewLevelUnlocked`. Not the base-game level |
| `UGSSEvent` / `FGSSEventTime` / `Event_BP_C` | native, BP | A scheduled event object: `InitializeEvent(PC, EventTime)`, `ActivateEvent`, `FinishEvent`, `TickObject`, `GetCurrenTime` / `SetCurrenTime`, `UpdateEventProgress`. BP events: `Event_Thief_C`, `Event_NewEmployee_C`, `Event_Bus_C`, `Event_Denis_C`, `Event_Elvis_C`, `Event_Sandstorm_C`, `Event_SandstormSpawn_C`, `ElectrocityEvent_C`, `Event_PromotionActivateParent_C`, `Event_MoneyTransfer_C`. Native: `URushHourEvent`, `UTrendingEvent`, `UEventElvis`, `UMoneyTransferEvent` |
| `UGSSFunctionLibrary` | native | `SpawnEvent(PC, EventTime)`, `SpawnEventFromClass`, `DespawnEvent`, `IsEventActive`, `GetEventFromClass`; old quests `IsOnQuest`, `HasPassedQuest`, `SkipToQuest`; `GetChallengeManager`, `GetAchievementManager`, `CreateObjectiveMarker` |
| `UTutorialManager` | native (`AGSSGameState.TutorialManager`) | Only `HappyAngry_Enabled` (`SetHappyAngryEnabled`): whether popularity counts yet |
| Tutorial popups | native, BP | `ATutorialVolume` (`OnOverlapBegin`, `ShowOnce`), `UMinigameTutorialWidget` (`FillTutorialInfo`, `CreateTutorial`), `MiniGames_Tutorial_C`, `WBP_PressForTutorial_C`, `WBP_TutorialQuest_C`, `AGSS_NewHud:AddTutorial`. Data in `UTutorialsDataAsset` (`FTutorialData` per `EGameActivityType`) |
| Quest HUD | BP widgets | `WBP_QuestHolder_C` (the "Current Tasks" panel *(hypothesis)*; binds the `UQuestSubsystem` delegates), `WBP_QuestInfo_C` (`UQuestInfoWidget`: `SetQuestInfo`, progress bar, +1 animation), `WBP_QuestTip_C`, `Quest_Complited_C`, `AObjectiveMarker` / `ObjectiveMarker_BP_C` (world markers, also used for non-quest items) |
| Event displays | native, BP | `UEventDisplay` children (`DE_Popularity_C`, `DE_Skippable_C`): the popup when popularity levels up or a building is upgraded. `AGSSGameState:AddEventDisplay`, `UPopularityRewardsDataAsset.RewardPerLevel` (`MapsToUnlock`, `MapsToRemove`, `EventToDisplay`) |
| Mail | native, BP | `UGSSMail` (`Mail_Uncle_01_C` ... ), sent by quests (`OnMailSend`), opened on the PC (`UPC_Mail:OpenMail`, `OnMailOpened`); history and `Opened` flags in `AGSSGameState.QuestHistory`. See "Implemented: mail" |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `UQuestSubsystem.ActiveQuestLines` (0x0100) | `TArray<UActiveQuestLine*>` | Running quest lines; each has `ActiveQuestData` (0x30), `ActiveObjective` (0x38), `bIsQuestLineFollowed` (0x51) | objective or quest finishes, a line starts |
| `UQuestSubsystem.FinishedObjectives` (0x0110), `bIsMainQuestLineCompleted` (0x0131) | soft class array, bool | Completed objectives (drives `HasObjectiveBeenCompleted`, feature unlocks) | objective finishes |
| `UCountableObjectiveBase.CurrentProgress` (0x88) / `MaxProgress` (0x8C) | int32 | Progress shown as "2/5" | `AddObjectiveProgress` |
| `UActionManagerSubsystem.UnlockableUIStates` (0x50), `UnlockableGameplayStuffStates` (0x60), `QuestItemsCollisions` (0x70) | arrays | **Which PC tabs, tools and features are open.** Gates much of the UI | quest game actions |
| `AQuestChallengeManager.ActiveChallenge` (0x2D8), `TimeUntilChallenge` (0x2F8), `TimeUntilChallengeCompletitionCheck` (0x2FC) | array, float | Running timed challenge and its timers | `StatUpdated`, ticks |
| `AGSSGameState.ActiveEvents` (0x09C0), `GSSEventsTime` (0x09D0) | arrays | Live events and their timers (`FGSSEventTime.CurrentTime` +0xC, `MaxTime` +0x1C, `EventsProgress` +0x30) | `SpawnEvent`, event ticks, `FinishEvent` |
| `AGSSGameState.bBusEventCanActivate` (0x093E), `bPostGameChallengesCanActivate` (0x0943), `bWarehouseStealingCanActivate`, `bDennisCanActivate`, `bElvisCanActivate`, `bSandstormCanActivate` | bool | Event gates | quest actions *(hypothesis)* |
| `AGSSGameState.QuestActive` (0x0988), `GSSQuestsSoft` (0x0990), `FinishedGSSQuestsSoft` (0x09A0), `QuestHistory` (0x09B0) | | Old quest system, mail history | old quests, mail |
| `AGSSGameState.HappyAmount` (0x0B30), `PopularityLevel` (0x0B34); `URenownType.RenownProgress` (0x60), `URenownLevelingType.RenownLevel` (0x78) | int32 | Popularity and its level (see `money.md`) | `UpdateHappyAngry` |
| `AGSSGameState.UnlockedMaps` (0x08A0), `UnlockedFeatures` (0x08C8) | `TArray<FName>` | Stream levels opened by popularity rewards | level-up |
| `UTutorialManager.HappyAngry_Enabled` (0x30) | bool | Popularity active | tutorial step |
| `AGSSPlayerCharacter.StatKeeper` (0x08E8) `.Stats` (0xC0) | `TArray<FGSSStatHolder>` | Lifetime stats for challenges and achievements | `AddValue` |
| `AAchievementManager.Achievements` (0x228), `OfflineAchievements` (0x238) | `TArray<FAchievementValue>` | Unlocked achievements | `NativeHandleAchievement` |
| save `UGSSSaveGame`: `SavedChallenges` (0x650), `SavedQuest` (0x6D0), `SavedQuestLines` (0x6E0), `SavedFinishedObjectives` (0x708), `SavedRenowns` (0xC60), `SaveTutorialManager` (0x30); `FGameStateSave.FinishedGSSQuests` (0x138), `GSSEventsTime` (0x158), `QuestHistory` (0x168) | | All of the above, per station | game save |

### Per player or per station

| Data | Scope | Co-op owner |
|---|---|---|
| Quest lines, objectives, unlocks, challenges, events, mail, popularity, popularity rewards, `HappyAngry_Enabled` | station (world save) | host |
| `UStatKeeper` stats (`GSS_Stats_<id>.sav`) | player profile | each player, local |
| Achievements (`AchievementProfile<id>.sav`, EOS) | player profile | each player, local |
| Tutorial popups (`ATutorialVolume`, `MiniGames_Tutorial_C`) | local UI | each player, local |
| Junkyard fame (`UFameManager`) | station (DLC save) | host (later) |

## Flow

### Stats, challenges and achievements (traced)

Fuel payout, `fuel-up-with-payment.log` 6.901, inside `AIHumanBase_BP_C:Task Result` (see `money.md`):
1. `GSSGameState:AddFuelMoney` (N), `GSSFunctionLibrary:GetStatKeeper` (N), **`StatKeeper:AddValue`** (N, object `StatKeeper`), which calls `QuestChallengeManager:StatUpdated` (N).
2. `GSSGameState:UpdateHappyAngry` (N), which calls `QuestChallengeManager:StatUpdated` again (`HAPPY_EARNED` *(hypothesis)*), then `Happy_Widget_C:OnHappyAngryUpdated`.
3. Same frame, from the minigame: `FuelMiniGame_C:FuelFinished_AchievementEvent` (S), `GSSFunctionLibrary:GetAchievementManager`, `AchievementManager:NativeHandleAchievement` (N), `AchievementManager_BP_C:WriteAchievementToOnlineSubsystem` (S), twice.

Register sale, `register-checkout.log` 59.319: `CashShop_BP_C:UI_EndOfMinigameNotification`, `GetStatKeeper`, `StatKeeper:AddValue`, `QuestChallengeManager:StatUpdated`, and `AchievementManager_BP_C:WriteAchievementToOnlineSubsystem` nested under `AddValue` (a `STAT` achievement checked natively by `HandleStatAchievement` *(hypothesis)*). `GSSPlayerState:AddMoney` also calls `StatUpdated` (`money.md`). `WriteAchievementToOnlineSubsystem` ran 7 times in the fuel trace, so it fires for achievements already owned *(hypothesis)*.

Other `StatKeeper:AddValue` callers (bytecode): `00_MaskBack_C` (lockpick), `AIHumanBase_BP_C`, `CashShop_BP_C`, `CameraSnapPoint_C`, `Employee_Cleaning_C`, `Employee_Fuel_C`, `PC_DecorationBase_WBP_C`, `TakeToilet_C`, two Chunchumanchu minigames.

### Quest line and objectives (static)

1. Load: `UGSSGameInstance` reads `SavedQuestLines` and `SavedFinishedObjectives`, then `QuestSubsystem:OnQuestsLoadedFromSave` and `TryToSetCurrentQuestLine`. `WBP_QuestHolder_C:TryToSetCorrectQuestLineAfterAsyncLoad` calls it again after async loads.
2. Objective start: `ObjectiveBase:StartObjective` binds the objective to its `UGlobalEventSubsystem` delegate and runs `StartActions` through `ActionManagerSubsystem:HandleAction` *(hypothesis)*. `QuestSubsystem:OnObjectiveStartedInternal` broadcasts `OnObjectiveStarted`; `WBP_QuestHolder_C:OnObjectiveStarted_Event` and `QuestInfoWidget:SetQuestInfo` redraw the panel; `GSSPlayerController_BP_C:OnObjectiveStarted_Event_0` also listens.
3. Progress: the delegate fires (for fueling: `TakeFuel_C`, the customer's task, broadcasts `OnCustomerCarFueled`), `CountableObjectiveBase:AddObjectiveProgress`, `OnCountableObjectiveProgressUpdated`, `QuestInfoWidget:OnCountableObjectiveProgressUpdated` (+1 animation).
4. Finish: `ObjectiveBase:FinishObjective`, `FinishActions`, `OnObjectiveFinishedInternal`, next class in `UQuestBase.ObjectiveOrder`. After the last one, `OnQuestFinishedInternal`, `Quest_Complited_C`, next quest in `UQuestLineBase.QuestOrder`. `UStartNewQuestLineGameAction` starts other lines. Quests can autosave through `GameManagerLibrary:AutoSave(World, Quest, ForceSave)` (`save.md`).

"Buy a workshop from main PC tab" is `MainGame_Q_46_O_01_BuyGarage_C`. It finishes on `GlobalEventSubsystem.OnBuildingUpgraded`, which the PC upgrade widget `PC_DecorationBase_WBP_C` broadcasts. On a client, buying from its own PC would fire it on the client only.

Only read-only quest calls show in existing traces: `ShelveToolBar_C:UnlockRestockTab` calls `QuestSubsystem:HasMainQuestBeenCompletedInThePast` and `HasQuestBeenCompleted` (`shelf-restock_warehouse-and-hand.log` 8.351). Features gate themselves on quest state this way.

### Random events

1. Setup on load: `GSSGameState_BP_C:CheckEvents` adds an `FGSSEventTime` to `GSSEventsTime` for each finished old quest's `EventsTimer`; the game state ubergraph and the level BP `DemoMapka_C` call `GSSFunctionLibrary:SpawnEvent(PC, EventTime)` per entry. Live events sit in `AGSSGameState.ActiveEvents`.
2. Each event binds the clock: `Event_Thief_C` and `Event_NewEmployee_C` use `GSSGameState.OnGameTimeHoursUpdated`; `Event_Bus_C`, `Event_Denis_C`, `Event_Elvis_C`, `Event_Sandstorm_C`, `Event_PromotionActivateParent_C` use `OnGameTimeUpdated`.
3. Hour tick, traced (`midnight-day-rollover.log` 39.835): `ShiftsManager:NextShiftStartsCheck`, `Event_Thief_C:CustomEvent`, `Event_NewEmployee_C:CustomEvent_0`, `Event_NewEmployee_C:RandomEmployees`, `GSSFunctionLibrary:FiltrBySubClass`.
4. Thief (static): the ubergraph checks the hour (`TimeStruct`), `bMagazineEnabled`, `bWarehouseStealingCanActivate`, the player's `CharacterMinigameState` and distance (`Vector_Distance`), rolls `RandomIntegerInRange`, then creates a widget and adds it to the viewport. `WBP_MagazineThief_C:StealProducts` rolls again and calls `InventoryComponent:RemoveSoftItem` on `GSSPlayerState.ItemInventory`. `StealSpecificCategoryItems` (biker DLC) can destroy decorations. The widget also calls `GSSGameState:UpdateHappyAngry`.
5. New employee: `Event_NewEmployee_C:RandomEmployees` picks candidates from `Employees_Stage_0_*` lists with `RandomIntegerInRange`, keyed on the central shop level (`OnActorLevelChange`).
6. Others: `Event_Bus_C:SpawnBus` rolls and checks `QuestSubsystem:IsQuestCurrentlyFollowed`; `Event_Denis_C` rolls a house; `Event_Sandstorm_C` rolls and calls `SpawnEvent` for `Event_SandstormSpawn_C`, which grants an achievement through `NativeHandleAchievement`.

### Popularity level-up (static, client side shipped)

`GSSGameState:UpdateHappyAngry` fills the bar; at the top the native fires `OnHappyAngryPopularityLevelUp(Level)`. `GSSGameState_BP_C:OnHappyAngryPopularityLevelUp_Event_0` runs the ubergraph (disassembled from the cooked asset):

1. `RewardPerLevel` of `GSSWorldSettings.PopularityAwardsData` is looked up for the level. No entry, or the entry's first `MapsToUnlock` sublevel is already loaded, and nothing happens.
2. Each `MapsToUnlock` name is added to `UnlockedMaps`; each `MapsToRemove` name leaves `UnlockedMaps` and goes into `MapsToUnload`.
3. `LoadStreamLevel` for each map to unlock, then `UnloadStreamLevel` for each map to remove (latent, one after another).
4. `GSSGameState:AddEventDisplay(EventToDisplay)`. That is the cutscene: `DE_Popularity_C` or `DE_Popularity_10_20_C` (one for levels 2 to 13, the other for 14 to 22) creates `WBP_PopularitySequence_C` ("station level N", read from `RenownSubsystem:GetRenownByClass`) and plays the `/Game/Sequencers/PopularityAward` level sequence. `DE_Skippable_C` / `DE_Base_C` hide the HUD, stop the player, mute music and offer the skip button.

`DA_DemoMapka_PopularityRewards` holds 22 levels. Levels 1 to 13 unlock `PopularityAward_N` and remove `PopularityAward_(N-1)` (level 1 has no display); 14 to 22 unlock `PopularutyAward_PartyTime_lvl02` to `lvl10`. The event grants nothing else: no money, mail or game actions.

**Co-op:** the event is blocked on clients (`ClientAuthority`), and the mirror copies `RenownLevel` without firing it. The award maps reach clients as bought maps (`BuildingShare`, "map PopularityAward_3 bought like the host's"). The cutscene is played by `LevelUpCutscene`: after each mirror redraw (the Count 0 `UpdateHappyAngry`) the client reads `RenownLevel`; `core::LevelUpWatch` takes the first reading as the starting level, and a reading one above every earlier one waits until that level's first award map has been in `UnlockedMaps` for 1.5 s (at most 6 s), then calls `AddEventDisplay` with the level's `EventToDisplay`. Only the display runs, so nothing is granted twice. Jumps of more than one level (host tools) and a level reached again after a drop play nothing. *Unverified in game:* that the event's `Level` is the new `RenownLevel`, and how a cutscene looks if the award sublevel is still streaming in.

### Tutorial popups (traced)

Walking into an `ATutorialVolume` runs `TutorialVolume:OnOverlapBegin`, `MiniGames_Tutorial_C:Construct`, `MinigameTutorialWidget:FillTutorialInfo` and the hint widgets `WBP_PressForTutorial_C` / `WBP_PressInTutorial_C` (18 overlaps across the traces). Nothing shared changes, so it is local UI.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `QuestSubsystem:OnObjectiveStartedInternal`, `OnObjectiveFinishedInternal`, `OnQuestStartedInternal`, `OnQuestFinishedInternal` | post (host) / pre (client) | **Host:** broadcast `QuestState`. **Client:** block unless applying host state |
| `CountableObjectiveBase:AddObjectiveProgress`, `SetObjectiveProgress` | post (host) / pre (client) | **Host:** `QuestProgress`. **Client:** block local progress; apply the host's with `SetObjectiveProgress` under a guard |
| `ObjectiveBase:FinishObjective` | pre (client) | **Implemented:** blocked on clients; the client finishes only to catch up with the host |
| `ActionManagerSubsystem:HandleAction` | pre (client) | Block every game action on clients (money, events, unlocks, mail, quest lines) |
| `ActionManagerSubsystem:SetUnlockableUIPartState`, `SetUnlockableGameplayStuffState`, `SetUnlockableUIUnlocked` | post (host) | Broadcast `UnlockState`; clients apply with the same calls |
| `UInteractionObjective:OnInteraction`, `UOpenMailObjective:OnMailOpened`, `UUpgradeBuildingObjective:OnBuildingUpgraded`, `UBuyObjective:OnPlayerBought`, `UFinishGameActivityObjective:FOnGameActivityFinished` | pre (client) | The client's objective copy saw a player event. Send `ObjectiveEvent` to the host instead |
| `QuestChallengeManager:StatUpdated`, `StartPostGameChallenge`, `ResetTimeUntilChallenge` | pre (client) / post (host) | **Client:** block. **Host:** `ChallengeState` |
| `GSSFunctionLibrary:SpawnEvent`, `SpawnEventFromClass`, `DespawnEvent` | pre (client) | Block; events exist on the host only |
| `Event_Thief_C:CustomEvent`, `Event_NewEmployee_C:CustomEvent_0` | pre (client) | **Already blocked** in `ClientAuthority` |
| `Event_Bus_C:OnGameTimeUpdated`, `Event_Denis_C:OnGameTimeUpdated`, `Event_Elvis_C:OnGameTimeUpdated`, `Event_Sandstorm_C:OnGameTimeUpdated`, `Event_PromotionActivateParent_C:OnGameTimeUpdated` | pre (client) | Block (roll dice or spawn); their actors come through `customers.md` |
| `WBP_MagazineThief_C:StealProducts`, `StealSpecificCategoryItems` | post (host) | Read the loot list and send `ThiefResult`; the warehouse change itself syncs through the shop share |
| `GSSGameState_BP_C:OnHappyAngryPopularityLevelUp_Event_0` | pre (client) | **Implemented:** blocked; `UnlockedMaps` come through `BuildingShare`, and `LevelUpCutscene` calls `AddEventDisplay` for the cutscene |
| `StatKeeper:AddValue` | post (host) | When the host credits a stat for a client's action (a client-served customer), send `StatCredit` to that client |
| `AchievementManager:NativeHandleAchievement`, `TutorialVolume:OnOverlapBegin` | none | Per player, leave alone |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Active quest line, quest, objective, progress, finished objectives | **host** | Mirror `QuestState` / `QuestProgress`; never advance on their own |
| Player-side objective triggers (interact, open mail, enter zone or vehicle, buy, upgrade, finish activity) | **host**, from the client's report | Send `ObjectiveEvent`; the host validates and fires the same delegate *(hypothesis: broadcasting works)* |
| Game actions (rewards, unlocks, mails, events, new quest lines) | **host** | Blocked; results arrive through money, `UnlockState`, `EventState` |
| Timed challenges, their timers and rewards | **host** | Show `ChallengeState` |
| Random events: whether, when, what (thief loot, employee offers, bus, Denis, sandstorm) | **host** (all rolls) | Blocked; show results (`EventState`, `ThiefResult`, `EmployeeOffers`) |
| Popularity and level-up rewards (maps, displays) | **host** | Apply `PopularityState` (`money.md`) and the unlocked maps |
| Stats | each player for their own actions; host credits shared work | Run their own `AddValue`; apply `StatCredit` |
| Achievements, tutorial popups | each player, local | Unchanged |
| Saving quest state | host save only | Clients must not autosave quest progress (`save.md`) |

## Sync design (draft)

The station starts in sync because joining loads the host's save. These messages keep it in sync afterwards. When implementing them, move them into `docs/protocol.md` and bump `k_protocol_version`. `QuestState`, `QuestProgress` and `ObjectiveEvent` below were built as `QuestState` (170) and `QuestReport` (171); see "Implemented: quest lines". The rest are still plans.

| Message | Dir | Channel | Fields |
|---|---|---|---|
| `QuestState` | host to all | reliable | per active line: line asset path, quest asset path, objective class path, `CurrentProgress`, `MaxProgress`, followed flag; finished objective added (class path) |
| `QuestProgress` | host to all | reliable | objective class path, `CurrentProgress`, `MaxProgress`, `bShowAnim` |
| `ObjectiveEvent` | client to host | reliable | kind (interaction, mail opened, quest zone, vehicle, bought, building upgraded, activity finished), argument (actor path, class path, enum, amount) |
| `UnlockState` | host to all | reliable | gameplay tag, kind (UI part or gameplay stuff), state |
| `ChallengeState` | host to all | reliable | active challenges (`ChallengeType`, `AmountNeeded`, `ActiveAmount`, `TimeToFinish`), `TimeUntilChallenge`, finished flag and award |
| `EventState` | host to all | reliable | event class path, active or finished, `FGSSEventTime.CurrentTime` |
| `ThiefResult` | host to all | reliable | list of (item class path, quantity), destroyed decoration paths |
| `EmployeeOffers` | host to all | reliable | candidate employee names (see the workers doc) |
| `StatCredit` | host to one client | reliable | `EGSS_Stat`, amount |

### How objectives advance (static, from the headers)

- `UObjectiveBase:StartObjective` and `FinishObjective` are BlueprintNativeEvents (they have `_Implementation`), so even native callers go through ProcessEvent. The mod can block `FinishObjective` and see both before they run. Most objective Blueprints (`MainGame_Q_46_O_01_BuyGarage_C` and so on) are data-only children of the native classes, but the tutorial ones have bytecode (bytecode lists under `research/extracted/Game/Quests/MainQuestLine`). Some override `FinishObjective` (Q02_O_02, Q10_O_02, Q21, Q22_O_03, Q24_O_02, Q29, Q31, Q32, Q35, `FuelPriceBoardObjective`, `PlaceSomeDecorationsObjective`); the engine then runs the override instead, through ProcessEvent or straight from another Blueprint's bytecode, and the override calls the parent at its end (Q02_O_02 only a frame later, after a level stream). Others call `FinishObjective()` from their own bytecode without overriding it, which runs the native directly with no ProcessEvent, so it can't be blocked: Q11 `OnFuelOrdered_Event`, Q13 `StartObjective` (tank above 20), Q20 `OnTruckOrdered`, Q25 `SpawnQUestItem`, Q28 `StartObjective` (`Parking_1` unlocked), Q30 `OnLoanEventTimeRunsOut`, Q33_1 `FinishObjectiveOnVIPSpawn`, Q33_2 `FinishQuest`.
- The objective handlers (`UFuelCarsObjective:OnCustomerCarFueled`, `UInteractionObjective:OnInteraction`, ...) are bound to dynamic delegates and also run through ProcessEvent. They call `AddObjectiveProgress` (a plain UFunction, called natively, so it can't be hooked) or `FinishObjective`.
- `UCountableObjectiveBase.bFinishObjectiveWhenMaxProgressIsReached` (0x90): a counting objective finishes itself when `CurrentProgress` reaches `MaxProgress` *(hypothesis: through `FinishObjective`)*.
- Rewards are `UGameAction` objects in `StartActions` (0x28) / `FinishActions` (0x38). `UGameAction` has no UFunctions, so the actions run natively and can't be hooked one by one. The paying ones are `UAddMoneyGameAction` (`MoneyToAdd`), `UAddGasStationFuelGameAction`, and `USpawnEventGameAction` (starts a station event). There is no XP action; popularity goes through `RenownPopularity`, which the field mirror already copies from the host.
- The quest panel (`WBP_QuestHolder_C`, `WBP_QuestInfo_C`) only listens to the `UQuestSubsystem` delegates, so driving the subsystem redraws it. Markers come from `USpawnObjectiveMarkerGameAction` in the start actions, so they follow once the objective starts locally.
- Quest assets are data assets with fixed paths (`/Game/Quests/MainQuestLine/Quest_46_BuyGarage/MainGame_Q_46_BuyGarage.MainGame_Q_46_BuyGarage` in the object dump), the same on every machine. An objective's place is its quest's index in `UQuestLineBase.QuestOrder` and its class's index in `UQuestBase.ObjectiveOrder`.

### Implemented: quest lines (game/quests)

`core/sync/QuestSync`, `game/quests/QuestShare` and `game/quests/Quests`. Always on (no setting). Messages `QuestState` (170, host to clients) and `QuestReport` (171, client to host).

- **Host:** reads `UQuestSubsystem.ActiveQuestLines` every 0.5 s. Per line it sends the line and quest asset paths, the active objective's class path, the quest and objective indices, and `CurrentProgress` / `MaxProgress` for counting objectives. Sent on any change and to each joiner. The host's game runs everything as in single player, so rewards are paid once, there.
- **Client, own progress:** `ObjectiveBase:FinishObjective` and every Blueprint override of it (`HookRegistry::block_overrides`: the script callback walks a Blueprint function's `SuperStruct` chain to the native, cached per function) are blocked during a client session unless the mod itself is catching up that objective. A finish that runs the native anyway (the bytecode calls above) is seen by a native pre hook and treated like a blocked one, logged as `<function> finished <objective> here and it can't be stopped`; a host-decided one is only logged (`finished here ahead of the host`). A blocked objective that is a player action (anything not in the host list below, and not counting) is reported once as `QuestReport{objective, done}`. Counting player objectives are polled: a rise in `CurrentProgress` since the host's last value is reported as `QuestReport{objective, added}`.
- **Host list** (events the host's game sees for every player, never reported by a client): `FuelCarsObjective`, `CharacterTasksFinishedObjective`, `GainRatingObjective`, `WaitObjective`, `ChallengeObjective`, `ReachFuelCapacityObjective`, `WatchSequanceObjective`, `WaitForDialogToFinishObjective`, `ClearSmallTrashObjective`, `ThrowBigTrashObjective`, `EmptyTrashContainerObjective`, and the tutorial Blueprints `MainGame_Q_19_O_03_ClearFootPrints_C`, `MainGame_Q_21_O_01_GetRidOfDenis_C`, `MainGame_Q_27_O_01_SetupShelfs_C`, `MainGame_Q_31_O_01_CollectMoney_C` (see "tutorial objectives"). A client serving a host customer counts through the host's own customer events.
- **Trash objectives** (quests 16 `ClearSmallGarbage`, 18 `ThrowBigTrash`, and any other asset using these classes): `UClearSmallTrashObjective:OnActorDestroyed(DestroyedActor)` and `UThrowBigTrashObjective:OnActorDestroyed` have the `AActor.OnDestroyed` signature, so they count a trash actor being destroyed on that machine, whoever caused it. When a client cleans a host piece, action 40 makes the host `K2_DestroyActor` its copy (`maintenance.md`), which fires the host's count; a client report on top counted it twice. A piece a client picks up and throws away should end the same way: item sync's `ItemGone` destroys the host's copy, which is the host's own litter actor *(hypothesis)*. So both are host-counted, and a client's own count is overwritten by the host's `QuestState`. `ThrowBigTrashObjective` also listens to `GlobalEventSubsystem.OnTrashContainerTrashAmountChanged`, which `Container_BP_C` broadcasts on the machine where a bag lands in the container; the host sees that too when item sync lands the host's copy there *(hypothesis)*.
- **`EmptyTrashContainerObjective`** (quest 17 `ClearTrashCans`) counts `GlobalEventSubsystem.OnTrashBinEmptied`. No Blueprint broadcasts it, so the native `EmptyTrash` does, and `BinShare` makes the host empty its own bin for a client's (action 100) *(hypothesis: the broadcast is in `EmptyTrash`)*. Host-counted, so a client report doesn't count it twice. No objective class counts dirt decals or the broom (none in `GSS2.hpp`).
- **Host, reports:** applied only if the objective is the current one on one of its lines (`judge_report`). Counting: `AddObjectiveProgress`, capped at the maximum. Others: `FinishObjective`. Anything else is ignored, so a report that crosses the host's own finish can't count twice.
- **Client, following:** per host line, `plan_line` compares the local line. Same objective: `SetObjectiveProgress` (and `SetObjectiveMaxProgress`) to the host's count. Within one quest the objective index orders them. Across quests the index in `QuestOrder` does not give the play order (in the 2026-12-04 test `MainGame_FuelPriceBoardQuest` sits before `MainGame_Q_46_BuyGarage` in `QuestOrder` but runs after it), so the client checks its own `UQuestSubsystem.FinishedObjectives`: if the host's objective is there, this game is past it (ahead, logged once and left alone), otherwise it is behind. Behind: `FinishObjective` on the local objective, one step per line per poll, which starts the next objective, its markers and the panel as in single player. `QuestCatchUp` finishes each local objective once and at most 10 times toward one host objective, then logs `finishing objectives here hasn't reached the host's ...` and stops. Missing lines are logged once.
- **Rewards on the client:** before any `StartObjective` or `FinishObjective` runs on a client, the paying actions are taken out of that objective's `StartActions` and `FinishActions` for good (the array count is lowered). Money, tank fuel and events come from the host through their own syncs. Three story events stay unless this game already runs one (`AGSSGameState.ActiveEvents`): `ElectrocityEvent_C` (Q01, turns the generators on), `Event_LoanPrologueEnd_C` (Q29, the loan timer Q30 and Q31 look for; without it Q31 finishes at once) and `Event_NewEmployee_C` (Q01; its rolls are blocked on clients and the field mirror copies the host's offers into it). None of them rolls dice; random station events stay the host's.
- **Catch-up side effects:** an override a catch-up lets through runs its own code (Q29 takes 5000 credits and refills every shelf, Q32 pays the credits back as money). `SyncSystem::before_replay` / `after_replay` bracket the finish: `MoneyShare` sends any change made before it, then puts the wallet back and logs `[GSSCoop/money] took back ...`; `ShelfShare` sends shelf changes made before it and keeps the ones it made (`[GSSCoop/shelves] kept N shelf changes ...`). The host's own finish pays and refills, and its states reach the client. Credits are left to the credits sync, which can use the same two calls.
- **Watch sequences:** a host-decided `WatchSequanceObjective` (Q02_O_02 `ElectricityOn_Sequence`, Q10_O_02 `Open_Sign_Sequence`) isn't finished by a catch-up while its local `SequencePlayer` plays, up to the sequence's length plus 3 s (15 s if the length can't be read), or for 3 s while it has no player yet (`bWaitForPlayerActive`). Logged once as `<objective> still plays its sequence here; finishing it after`. `core::SequenceHold`.
- **Saves:** clients' world saves are already set aside by `SaveGuard`, and the joiner loads the host's fresh save, so the host's quest progress wins.

### Implemented: tutorial objectives (game/quests)

`game/quests/TutorialObjectives`, from the bytecode lists, not traced.

- **Q21 `GetRidOfDenis`:** its `StartObjective` sprays a `DenisDecal_C` on every `CustomizationHousePart` tagged `DecalEvent` (`BeginDeferredActorSpawnFromClass`, `FinishSpawningActor`, then `Array_Add` to the wall's `InteractableDecals`). The host's are copied to clients by the litter share (protocol 38), so a client's own would be a second set: the host's `on_announce` only matches host strangers, and a local one bound to a host record would be reported cleaned when removed. A post hook on `GameplayStatics:FinishSpawningActor` whose bytecode caller belongs to `MainGame_Q_21_O_01_GetRidOfDenis_C` destroys the decal at once on a client, and the next tick takes it out of the walls' lists (`remove_from_walls`), logged as `removed this game's own N Dennis graffiti`. `ForceDenis` is already blocked on clients by `DennisShare`. Q21 itself is host-decided.
- **Q22_O_03 `PaintSprayedWalls`:** counts walls whose `InteractableDecals` empties; `OnDenisDecalPaintedOver` fires only on the painter's machine (`events.md`), so a client's painting is reported as progress and the host adds it. Reaching the maximum on the host finishes it through `bFinishObjectiveWhenMaxProgressIsReached` *(hypothesis)*. Not handled: the host's markers on walls a client painted stay until the objective ends.
- **Q19_O_03 `ClearFootPrints`:** counts `OnInteractableDecalDestroyed`, broadcast natively when a decal goes *(hypothesis)*; a client's cleaning destroys the host's copy (action 40), so it is host-counted.
- **Q27 `SetupShelfs`:** counts shelves placed; a client's placement spawns the host's piece (action 130), which fires the host's count *(hypothesis: through `OnPlaceableActorInitialized`)*. `PlaceSomeDecorationsObjective` stays client-reported: the host only calls `TrafficManagerSubsystem:OnMovableDecorationPlaced` for a client's decoration, not the global broadcast the objective counts *(possible double count if it does)*.
- **Q30 `CashRegister`:** finishes only from `OnLoanEventTimeRunsOut`, straight from bytecode. That event is blocked on clients, so the host's loan timer decides it and the client catches up.
- **Q31 `CollectMoney`:** counts the host's credits (`OnCharacterCreditsDelegate`), so host-decided.
- **Q25 `HangDustBowlPainting`:** no painting is spawned by the objective (an older audit said each machine spawns one). `SpawnQUestItem` is bound to the local player's `OnPlayerActorSpawned` and finishes when a placeable named "Dust Bowl Painting" has a `CurrentSnapPoint`. The painting comes from the Q24 trunk (`00_MaskBack_C:RandomAwards`, blocked on clients). A client hanging it finishes it natively, which the native pre hook reports; the host hanging it finishes it on the host and the client catches up. Whether both machines end up with a painting depends on how the Q24 trunk item is shared *(not checked here)*.

Hypotheses to confirm in game: the finish actions run inside `FinishObjective` (not a later frame); `SetObjectiveProgress` below the maximum doesn't finish; `FinishObjective` on the client starts the next objective in the same frame or soon after (async loads only delay the catch-up); a Blueprint override's `SuperStruct` is the function it overrides (the name and class check is the fallback); a native called from bytecode gets the caller's frame, so `HookCall::caller()` names the Blueprint function.

### Implemented: mail (game/quests)

`core/sync/MailSync`, `core/sync/MailListSync`, `game/quests/MailShare` and `game/quests/Mail`. Setting `[Sharing] CopyHostValues`. Messages `MailRead` (180, host to clients), `MailOpened` (181, client to host) and `MailList` (182, host to clients). Host tools row "Add a mail" in `game/tools/MailTools`.

How the game does it (static, from `GSS2.hpp`, the bytecode lists and `2026-12-02_workshop-restore-upgrade.log` 25.983):
- **The mail list is `AGSSGameState.QuestHistory`** (0x09B0), a `TArray<FQuestHistory>` of `{TSubclassOf<UGSSMail> Mail, FTimeStruct TimeHistory, bool Opened}` (0x20 bytes, `Opened` at 0x18). It is saved as `FGameStateSave.QuestHistory`. A mail is known by its class (`/Game/Blueprints/Events/Mails/Mail_Uncle_01.Mail_Uncle_01_C`), the same on every machine; the time it arrived differs.
- **Arrival:** quest objectives carry `USendEmailGameAction` (`MailClass`) in their start or finish actions, which fires `GlobalEventSubsystem.OnMailSend`. `WBP_QuestHolder_C:OnMailSend` then calls `GSS_Notification_Manager:CreateNotification` for `ENotificationType::ShowMail` (14), the "new mail" side notification. DLC mails are added by `Gas_Station_1_BP_C:CheckDLCMails` at begin play from the station level (`Array_AddUnique` on `QuestHistory`, then `CreateNotification`).
- **Reading:** the PC mail tab is native (`UPC_Mail:OpenMail`, `UPC_Mail_Position` with its own copy `MailStruct` and `RefreshImage`, `UPC_Mail_Description:SetDescription`). Opening one sets `Opened` and broadcasts `GlobalEventSubsystem.OnMailOpened(MailClass)`, which `UOpenMailObjective` listens to *(hypothesis: the native body isn't visible; not traced)*.
- **Red dots:** `UGSSMail.RedDotTag`, `UActionManagerSubsystem:AddRedDotTagIfNotExists` and `AGSS_NewHud.CurrentRedDotTags` look like the PC's red dot for unread mail *(hypothesis)*.
- **Both machines get the same mail.** Clients don't block game actions; quest catch-up only takes out the paying ones, so `USendEmailGameAction` runs when the client's objective starts or finishes, a little after the host's. DLC mails follow the station level, which comes from the host's save. Mail can differ only while a client's quest line is ahead of the host's (`QuestShare` leaves it alone then) or behind it. The read set is matched by class, so it doesn't matter when or whether the mail arrived: mail read elsewhere is marked read here as soon as it shows up. Mail the host has and a client lacks is added on the client (below); mail only a client has is left alone.

Sync:
- **Both sides** read `QuestHistory` every 0.5 s.
- **Host:** the station's read set is everything opened in its game plus clients' `MailOpened`. The first read of a session learns what was already read; any growth is broadcast as `MailRead` (the whole set, at most 255 classes) and sent to each joiner.
- **Client:** waits for the host's first `MailRead`, then reports mail its player opens as `MailOpened`. Mail read before the session isn't reported again unless the host hasn't read it.
- **Applying:** an unread local entry in the station set gets `Opened = true`, as do the entries of an open PC mail list (`RefreshImage` redraws the icon). When no unread mail is left, the `ShowMail` side notification is taken down with the manager's `CreateNotification(bShow=false, ShowMail, DEFAULT)`, the call the game's tasks use for theirs. `RemoveNotification` alone left the line on a client's screen (Joel's test, 2026-12-10), so a line still there afterwards is also removed from its box (`RemoveFromParent`). The objective side needs nothing here: a client's own `OpenMailObjective` is reported through `QuestReport`, and the host's quest state reaches clients through `QuestState`.
- Red dots aren't changed. If the HUD still lists a marked mail's `RedDotTag` in `CurrentRedDotTags`, `[GSSCoop/mail] the HUD still has red dot ...` is logged once.

Mail list (which mail exists):
- **Host:** sends `MailList` (each class in its `QuestHistory` once, with its `TimeHistory` and `Opened`; at most 255, the newest kept) when a class joins or leaves the history, and to each joiner right after `MailRead`. Reading a mail isn't a change; that goes through `MailRead`.
- **Client:** keeps the host's last list and, on each 0.5 s poll, appends the classes its history lacks: the host's arrival time, `Opened` if the host opened it or the station read set has it. This is what `Gas_Station_1_BP_C:CheckDLCMails` does for DLC mail (append to `QuestHistory`, then `CreateNotification(true, ShowMail, DEFAULT)`), and the side notification is shown the same way, once per unread mail added. The array is grown with `GMalloc` like the other in-place arrays. `OnMailSend` isn't broadcast and no `USendEmailGameAction` runs, so no objective starts or finishes and nothing pays; mail has no reward of its own. A class that doesn't load is skipped (`ReplicaSpawner::load_class` logs it once per map) and one that isn't a `GSSMail` is skipped with one error line. One line per batch: `[GSSCoop/mail] added N mails the host has: ... (M unread)`.
- **Mail only a client has stays.** It comes from that client's own quest line being ahead (its objectives ran there), the host gets the same mail when its line catches up, and the client's quest line may still need it (an `OpenMailObjective`). Taking entries out of an array the game owns is riskier than leaving one extra line in the PC list.
- Not handled: a PC mail tab open while mail is added shows it only when reopened; red dot tags for added mail aren't set (the DLC path doesn't set them either). If the client's own quest line later sends the same mail natively, whether the game adds a second entry is unknown (*hypothesis: native code adds unique*).

### Implemented: challenges (game/quests)

`core/sync/ChallengeSync`, `game/quests/Challenges` and `game/quests/ChallengeShare`, always on. Message `ChallengeState` (172, host to clients). Host tools rows in `game/tools/ChallengeTools`.

How the game does it (static, from the exe, not traced):
- **`AQuestChallengeManager` layout:** `ActiveChallenge` (0x2D8, `TArray<FQuestChallenge>`, 0x14 each: `ChallengeType` u8 at 0, `AmountNeeded` 4, `TimeToFinish` 8, `ActiveAmount` 0xC, `HappyAmountAwardOnComplete` 0x10), `ActiveQuestData` (0x2E8), `ActiveObjectiveData` (0x2F0), `TimeUntilChallenge` (0x2F8), `TimeUntilChallengeCompletitionCheck` (0x2FC, the running timer).
- **Tick** (0x141516660): with no challenge, it counts `TimeUntilChallenge` down; below 0 it picks a random challenge from the data asset (CRT `rand`, unseeded) and starts it inline, so no hookable call shows it. If `AGSSGameState.bPostGameChallengesCanActivate` (0x943) is off, the countdown is reset instead. Then the timer is set to `TimeToFinish`. With a timed challenge running, the timer counts down and `OnPostGameChallengeTimerUpdate` fires each tick; at 0 it calls `FinishPostGameChallenge(IsActiveChallengeComplete())`.
- **`StatUpdated(Stat, Value)`** adds `Value` (a delta) to the first matching part's `ActiveAmount`, fires `OnChallengeObjectiveUpdated` and checks completion natively. It is reached through `StatKeeper`'s dynamic delegate, so it can be hooked.
- **`StartPostGameChallenge(C)`** (exec only) empties the quest and objective pointers, appends `C` and fires `OnPostGameChallengeStarted`. It doesn't set the timer.
- **`FinishPostGameChallenge(bSuccess)`** (not a UFunction): on success, `UpdateHappyAngry(award, this, CHALLENGES, None)`; always `OnPostGameChallengeComplete`, empty array, `ResetTimeUntilChallenge`, tick on.
- **Kinds:** a timed (post-game) challenge has parts and both pointers null; quest and objective challenges (`StartObjectiveChallenges`, not timed) set one pointer.

Sync:
- **Host:** reads the manager every 0.25 s and sends `ChallengeState` when a challenge starts, ends or counts, every 3 s while a timed one runs (for the timer), and to a joiner. Its counts already include clients' stats (`StatsShare` repeats a client's `StatKeeper:AddValue`).
- **Client:** `StatUpdated` is blocked unless the mod calls it, and the countdown to a challenge of its own is held at 1,000,000 s (reset to the game's range when the session ends). For a new host timed challenge it empties its own, calls `StartPostGameChallenge` with each part (turning `bPostGameChallengesCanActivate` on for the call), adds the host's counts through `StatUpdated` and sets the timer to the host's, minus the message's age, never below 0.5 s. When the host's ends, the client's timer is set to 0.01 s so its own tick ends it with the host's counts: the popup shows and the reward goes through `UpdateHappyAngry`, which `PopularityShare` leaves to the host. Quest and objective challenges start with their quest on the client; only their counts are taken from the host.

Parameter names are from `GSS2.hpp` (`StatUpdated(StatUpdated, ValueUpdated)`, `StartPostGameChallenge(ChallengeToStart)`). Not traced: whether the client's challenge panel and end popup read right when the mod starts and ends its challenge.

### Implemented: story moments (game/story)

`core/sync/StorySync`, `game/story/StoryShare`, `PhoneCalls`, `PrologueScene` and `VipMarker`. Always on. Messages `StoryCue` (183, both ways; the host relays a client's to the others with its player) and `StoryState` (184, host to clients). Sources: `BP_PhoneBooth_01`, `WBP_PhoneNotification`, `DA_PhoneCallsInfo`, `BikerTrigger`, `MainGame_Q_32_O_01_PhoneCall3`, `MainGame_Q_33_2_O_01_ServingVIP` (readable bytecode in `research/extracted`), `Player_AnimationManager` (disassembled from the pak).

How the game does it:
- **Phone calls** (quests 03, 29, 33 and later 42, 55, 63, 75, 78) are native `UPhoneCallObjective`s. The objective rings `BP_PhoneBooth_01_2` (`APhoneBooth:StartRinging`; the ring is `RingingAudio`); the player who answers gets `WBP_PhoneNotification_C` (`CallType`, `bShowUncleShelfeAnimation`; its Construct fills the text from the call type a second later) and the call's `CallCue` voice from `DA_PhoneCallsInfo.PhoneCalls`. Closing the widget may open `UncleShelvesAnim_WBP` or `WBP_uncle_money_anim`, both only animations. Nothing in the widget changes game state.
- **Quest 32** ("Answer the Call (3)") is not a phone call objective. Its Blueprint rings the booth, spawns `BikerTrigger_C`, and finishes on `GlobalEventSubsystem.OnPrologEndSequanceFinished`; its `FinishObjective` override pays the loan out (`AddMoney(credits + 5000)`, `AddCredits(-credits)`) and destroys `UncleCar_Seq`. The trigger fires only for the local player: it stops them, fades the ring and the soundtrack (`PushSoundMixModifier(FadeSoundtrack)`), and calls `Player_AnimationManager_C:PrologueEnd`. That hides the UI, locks camera, movement and input, turns the view level, spawns `Biker_ActorBp_C` at the player and plays the biker attack montages, then loads `Uncle_Sequencer` and runs `PrepareMapForCinematic(destroy cars, destroy customers, restart Rudy, stop car spawns)` and the `Uncle_Seq` sequence (state `CINEMATIC`). Its event track calls `UncleWakeUpSeq` (getting-up montage, then camera, movement, UI and input back). At the sequence's end `Finishquest` raises `OnPrologEndSequanceFinished`, calls `OnCinematicEnd` and pops the sound mix. Nothing moves the player.
- **Quest 32_2** (`ServingVIP`) marks `UVIPSubsystem.CurrentVIP` when it starts, and the VIP from `OnVIPSpawnedOnMap` later (`VIPSpawned`, `CreateObjectiveMarker(self, ObjectiveMarker_BP_C, ..., VIP, 1000, 1000, 0)`).

Sync:
- **Calls:** a `Construct` post hook on `WBP_PhoneNotification_C` notes each call widget; 0.2 s later its `CallType` and shelf flag are read and sent as a `StoryCue`. Every other machine stops its booth ringing, opens the same widget with those two fields set, and plays the voice with `PlaySound2D`. Nothing is finished; quest progress stays with `QuestShare`. A cue seen once within 30 s (two players answering together) is not shown again.
- **Booth:** the host reads `RingingAudio:IsPlaying` every 0.5 s (a ring counts as stopped after 2 s of silence) and sends it in `StoryState`. A client whose own reading still differs after 1.5 s calls `StartRinging` or `StopRinging`, once per 10 s. This also stops the ring quest 32 leaves on a machine that didn't play the scene.
- **Prologue scene:** a pre hook on `PrologueEnd` sends a `StoryCue`. Every other machine plays the scene for its own player as the trigger would (ring stopped, sound mix pushed, movement stopped, `PrologueEnd` on the player's `PlayerAnimationManagerBase`) once that player is on foot, out of menus and minigames and not reading a call; after 120 s it gives up, and the host then finishes quest 32 itself. The trigger's overlap is blocked once the scene played or waits here. Quest 32's `FinishObjective` override is blocked once the objective is in `FinishedObjectives`, so the second machine's scene end never pays the loan twice. 6 s after the scene's end (or 300 s after its start without one) a player still in `CINEMATIC`, or with camera or movement still prevented, is let go (prevent flags off, state `NORMAL`, `UnHIdeUI`, `EnableInput`).
- **VIP:** the host sends its VIP's customer id in `StoryState`. A client calls `VIPSpawned(replica)` on any running objective that has that function, once per objective and VIP. The objective's own finish removes the marker, as on the host.
- **Tutorial hints** need nothing: `PickUpJerCanTut_C` is a `SpawnWidgetGameAction` in quest 07's finish actions, which catch-up runs (only the paying actions are taken out); `WBP_TutorialQuest_C` comes from quest 10's `FinishObjective` override (run by catch-up's `FinishObjective`) and quest 21's `StartObjective` (run when the next objective starts); quest 22's `MiniGames_Tutorial_C.CreateTutorial` answers the local player's own `OnPlayerActorSpawned` when they equip the brush.

Not verified in game: that the native objective sets `CallType` within 0.2 s of `Construct`; that a call widget made by the mod reads like the game's; that `RingingAudio` plays steadily while ringing; that the replayed scene plays cleanly where the player stands (in the shop, on stairs); that `PrepareMapForCinematic` on a client only clears replicas the replica sync brings back; that `CustomerShare` knows the VIP's pawn; that finishing `ServingVIP` removes the marker made on a replica.

### Randomness

- `Event_Thief_C:ExecuteUbergraph_Event_Thief`: `KismetMathLibrary:RandomIntegerInRange` (whether the thief comes).
- `WBP_MagazineThief_C:StealProducts`: `RandomIntegerInRange` (what and how much is stolen). Runs in a widget.
- `Event_NewEmployee_C:RandomEmployees`: `RandomIntegerInRange` (offered employees).
- `Event_Bus_C:SpawnBus`, `Event_Denis_C:ExecuteUbergraph_Event_Denis`, `Event_Sandstorm_C:ExecuteUbergraph_Event_Sandstorm`: `RandomIntegerInRange`.
- Native, not visible as Kismet calls *(hypothesis)*: `URushHourEvent:PickRandomHour`, `UTrendingEvent:PickMoviesToEvent`, `URenownTidalWave` (`ChanceToAngerVolcano`, `ChanceToPleaseVolcano`), `UActionManagerSubsystem:TriggerRandomNPCDialogue`, post-game challenge timing (`Min/MaxTimeBetweenPostGameChallenges`) and choice (`LateGameChallengesLowPopularity` / `HighPopularity`).
- No `RandomStream` in any of these. Quest lines themselves are fixed data; no roll was found in objective code.

## Open questions / next traces

- [ ] **Trace: countable objective.** On a save with a counting objective active (fuel N cars, serve N customers, throw N trash), do one unit of it. Watch `UFuelCarsObjective:OnCustomerCarFueled` (or the matching handler), `CountableObjectiveBase:AddObjectiveProgress`, `QuestInfoWidget:OnCountableObjectiveProgressUpdated`, `WBP_QuestHolder_C` events. Confirms who broadcasts the delegate and the argument values.
- [ ] **Trace: finish an objective.** On the level 2 save, buy the workshop from the main PC tab ("Buy a workshop from main PC tab"). Watch `PC_DecorationBase_WBP_C`, `UpgradeBuildingObjective:OnBuildingUpgraded`, `ObjectiveBase:FinishObjective`, `QuestSubsystem:OnObjectiveFinishedInternal`, `ActionManagerSubsystem:HandleAction` (which actions), `SetUnlockableUIPartState`, `GameManagerLibrary:AutoSave`, mail, and the next objective's `StartObjective`.
- [ ] **Trace: thief event.** Stock the warehouse and play through the hours when the thief can come (night *(hypothesis)*), staying near the shop. Watch `Event_Thief_C:CustomEvent`, `WidgetBlueprintLibrary:Create` (which widget), `WBP_MagazineThief_C:StealProducts`, `InventoryComponent:RemoveSoftItem` with arguments, `GSSGameState:UpdateHappyAngry`. Note whether the thief only comes when the player is close.
- [ ] **Trace: new employee offers.** After an hour tick, open the PC employee tab. Watch `Event_NewEmployee_C:RandomEmployees` and where the offers are stored (`Event_NewEmployee_C.CurrentEmployee`, the PC widget).
- [ ] **Trace: timed challenge.** On a save that shows the challenge widget (`WBP_ChallangeMaster_C`), wait for a challenge to start and complete it. Watch `QuestChallengeManager:StartPostGameChallenge` / `StartChallenge`, `StatUpdated` arguments, `FinishPostGameChallenge`, `ResetTimeUntilChallenge`, the happy award.
- [ ] **Trace: popularity level-up.** Serve customers until the bar fills. Watch `GSSGameState:UpdateHappyAngry`, `RenownSubsystem:HandleRenownChange`, `GSSGameState_BP_C:OnHappyAngryPopularityLevelUp_Event_0`, `GameplayStatics:LoadStreamLevel`, `GSSGameState:AddEventDisplay`, `DE_Popularity_C`.
- [ ] **Trace: open a quest mail** on the PC (mail read state sync is built on the static reading; this would confirm it). Watch `UOpenMailObjective:OnMailOpened` and the `QuestHistory` entry.
- [ ] **Two-player check (Joel runs it):** host and client on the same save, client fuels a car and picks up a quest item. Pass: only the host's quest panel advances and the client shows the same count. Fail: the client's panel moves on its own, or nothing moves.
- [ ] What does `GSSFunctionLibrary:GetStatKeeper` return on a joined client (its own character, or player 0)?
- [x] Can the client apply host progress without paying? Implemented with `SetObjectiveProgress` and `FinishObjective` with the paying actions taken out first; confirm in game.
- [ ] Is the old `UGSSQuest` path dead in current saves (`AGSSGameState.QuestActive` null)? Only `CheckEvents` seems to use it.
- [ ] Does `WriteAchievementToOnlineSubsystem` go to Steam or only EOS? It calls `EOSAchievmentsSubsystem:UnlockAchievmentsForLocalPlayer`; `OnlineSubsystemSteam` is also loaded.
- [ ] Should a client earn stat achievements for customers it serves (via `StatCredit`), or only for its local minigames?

## Sources

- Traces (`research/traces/`):
  - `2026-12-01_fuel-up-with-payment.log`: `StatKeeper:AddValue` and `StatUpdated` at 6.901 (lines ~274-279), achievements at 4.783, 6.901 and 15.784
  - `2026-12-01_register-checkout.log`: stat and achievement at 59.319 (lines ~2447-2450)
  - `2026-12-01_midnight-day-rollover.log`: hour tick events at 39.835 (lines ~1003-1006)
  - `2026-12-01_shelf-restock_warehouse-and-hand.log`: `HasQuestBeenCompleted` at 8.351 (line ~686)
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`):
  - `GSS2.hpp`: `UQuestSubsystem`, `UQuestLineBase`, `UQuestBase`, `UActiveQuestLine`, `UObjectiveBase` and children, `UGlobalEventSubsystem`, `UActionManagerSubsystem`, `UGameAction` children, `AQuestChallengeManager`, `UPostGameChallengesDataAsset`, `UStatKeeper`, `UGSSStatSave`, `AAchievementManager`, `UAchievementProfile`, `URenownSubsystem`, `URenownType` children, `UFameManager`, `UGSSEvent`, `UGSSQuest`, `UTutorialManager`, `ATutorialVolume`, `UMinigameTutorialWidget`, `AGSSGameState`, `UGSSSaveGame`, structs `FGSSEventTime`, `FQuestChallenge`, `FSavedActiveQuestLine`, `FGameStateSave`
  - `GSS2_enums.hpp`: `EGSS_Stat`, `EQuestState`, `ERenown_Reasons`, `EGameActivityType`, `EAchievementType`, `EGameAction`
  - `EOSManagers.hpp`: `UEOSAchievmentsSubsystem`
- Bytecode: `Event_*_C`, `ElectrocityEvent_C`, `WBP_MagazineThief_C`, `GSSGameState_BP_C`, `DemoMapka_C`, `GSSQuest_Base_C`, `Modular_Quest_C`, `WBP_QuestHolder_C`, `WBP_ChallangeMaster_C`, `AchievementManager_BP_C`, `Happy_Widget_C`, `PC_Station_Renown_C`, `MiniGames_Tutorial_C`, `GSSPlayerController_BP_C`
- Related docs: `money.md`, `time.md`, `save.md`, `customers.md`, `shop.md`
