# Customers & AI spawning (incl. trunk loot RNG)

> **Status:** draft.
> **Sources:** `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (Trace 1), `research/traces/2026-12-01_customer-visit-angry.log` (Trace 2), dump build `research/dumps/build-22000268`.

## Summary

`UAIManager` (BP `AIManager_BP_C`, a component on the game state) picks a random vehicle, character and task list, then spawns a customer car with an AI driver. The driver runs a task chain (`UTaskBase` subclasses such as `GoToHome_C`, `GoRelaxCustomer_C`, `TakeProduct_Base_C`, `GoToCash_C`, `TakeFuel_C`) through a behaviour tree, and despawns when it reaches an `ExitPoint_BP`. Every step is driven by local RNG and timers. A task that ends in `TaskFalse` (for example an abandoned checkout) runs `AIHumanBase_BP_C:Task Result`, which calls `GSSGameState:UpdateHappyAngry` (the global popularity counter) and `GSSGameState:AddCashMoney`, then the customer walks home. Co-op therefore needs the host to make every spawn, task, loot, mood and despawn decision, and clients to show replicas without running their own spawner.

## Classes

| Class | Kind | Role |
|---|---|---|
| `UAIManager` (`/Script/GSS2.AIManager`) | native | Spawner: random vehicle/character/tasks, spawn limits, task chances |
| `AIManager_BP_C` (`/Game/Blueprints/Managers/AIManager_BP`) | BP | Overrides `TrySpawnVehicle`, `GenerateCustomerTask`, `GenerateVehicleTask`. Instance `AIManager_BP1` |
| `GSSGameState_BP_AiManger_C` | BP | Game state that owns `AIManager_BP1` (field `AIManager_BP1`) |
| `AAISpawnPoint` / `AISpawnPoint_BP_C` | native/BP | Spawn timer (`MinTime`, `MaxTime`, `TimeToSpawn`), traffic impact, `ExitPoint` |
| `AAIExitPoint` / `ExitPoint_BP_C` | native/BP | Overlap box that triggers despawn; has a `Home` actor |
| `AAICharacterBase` → `AIHumanBase_BP_C` → `AIHuman_NBM_{Female,Male}_BP_C` → `Customer_NBM_*_C` | native/BP | The customer pawn. `Customer_*` headers are empty subclasses (appearance is in class defaults) |
| `ACharacterController` → `AI_Human_C` | native/BP | Customer AI controller: `StartAI`, `InitiativeTask`, `StopInitiativeTask` |
| `UTaskBase` → `UGSSTask` → `UIteractableActorTask` → `GoToHome_C` | native/BP | One step of a customer's plan |
| `GoRelaxCustomer_C`, `GoToLotteryRelax_C`, `TakeLotteryTicket_C` | BP tasks | First steps after leaving the car (Trace 2). The lottery tasks finish at once on this save |
| `TakeProduct_Base_C` → `TakeSoftDrink_C`, `TakeFood_C` | BP tasks | Shopping: `GenerateShoppingList` (`Chance Roll`), `PickValidShelves`, `PickSpecificShelf`, `TakeProduct` |
| `UTaskCash` → `GoToCash_C` | native/BP | Queue at the register and pay. `OnTaskSuccess` / `OnTaskFailure`, `OnAnimEnd` |
| `ACashShop` / `CashShop_BP_C` | native/BP | Register: queue, checkout minigame, strikes (details in `shop.md`) |
| `Happy_Widget_C`, `TestScalingWidget_C` | BP widgets | HUD popularity bar and one per-customer mood widget (`UpdateHappy`) |
| `AGSSWheeledVehicle` → `00_Vehicle_C` → e.g. `AmericanPickup_BP_C`, `NewCar_08_BP_C` | native/BP | Customer car; holds `Driver`, path points, parts, `ItemInventory` |
| `AAIVehicleController` / `AIVehicleController_BP_C` | native/BP | Vehicle AI controller (`VehicleState`, `VehicleMoveState`) |
| `UNewVehicleMovementComponent` | native | Spline driving, obstacle checks, teleport, road-end destroy |
| `APathfindingManager` / `PathManager_BP_C` | native/BP | Road graph search (`FindPath`) over `APathPoint`s |
| `APathPoint` (e.g. `UnlimitedPoint_BP_C`) | native | Road/parking node; reserve/unreserve per actor |
| `AGSSWayPoint` | native | Walk target for a customer (`OwnerAICharacter`) |
| `ABackMask` → `00_MaskBack_C` → e.g. `NewCar_08_MaskBack_C` | native/BP | Trunk (a `AVehiclePart`); rolls loot at BeginPlay |
| `UInventoryComponent` | native | Item slots and money of the trunk/vehicle/character |
| `UTrafficManagerSubsystem` | native | Traffic impact and traffic events (feeds spawn rate) |
| `URushHourEvent` | native | `PickRandomHour` → `SelectedHour` |
| `UDA_SpecificShoppingAITask` | native data asset | `SpecificShoppingTypeTasks` (`FSpecificShoppingTypeTask` with `PercentChance`) |
| `AGSSNPAIManager` / `GSSAIManager_BP_C`, `AGSSNPAICharacterBase` | native/BP | Separate "NopeAISystem" NPCs (`SpawnJoe`, `Gender`, `LanguageAccent`). Not seen in the trace; likely story NPCs, not customers (hypothesis) |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `UAIManager.MaxVehiclesOnMap` / `MaxCinemaVehiclesOnMap` | int32 | Customer count cap | `SetMaxVehiclesOnMap`, upgrades (hypothesis) |
| `UAIManager.ChanceFuel` / `ChanceRepair` / `ChanceCarWash` | float | Visit-type chances | Config / progression (hypothesis) |
| `UAIManager.*Percent` (`ToiletPercent`, `FoodPercent`, `SoftDrinksPercent`, `DLCAirstrip_*Percent`, ...) | float | Shopping-task chances | `ResetFrequenceOfTasks(Variation)` (hypothesis) |
| `UAIManager.ValidCustomerShopTasks` | `TArray<FCustomerShopTask>` | Task class + `PercentageChance` | Unlocks (hypothesis) |
| `UAIManager.VehiclesToSpawn`, `VIPVehicles`, `NBM_NormalCharactersToSpawn`, ... | soft class arrays | Spawn pools | Static / DLC |
| `UAIManager.CurrentSpawnPoint` | `AAISpawnPoint*` | Last spawn point | `SetCurrentSpawnPoint` |
| `AAISpawnPoint.MinTime` / `MaxTime` / `TimeToSpawn` | float | Spawn timer window and countdown | Every tick / `SetTime`, `OnTrafficImpactUpdated` |
| `AAISpawnPoint.LastVehicleSpawned` | `AGSSWheeledVehicle*` | Last car from this point | Each spawn |
| `UTrafficManagerSubsystem.CurrentTrafficEventID` / `UpcomingTrafficEventID` (+ start times) | int32, `FTimeStruct` | Traffic events that scale spawns | `TryScheduleNextTrafficEvent`, game time |
| `URushHourEvent.SelectedHour` | int32 | Rush hour | `PickRandomHour` (RNG) |
| `AAICharacterBase.TaskList` | `TArray<FTaskStruct>` | Remaining plan (`TaskBase` class, `TasksProgress`, `TargetActor`) | Spawn, `GetNextTask` |
| `AAICharacterBase.CurrentActiveTask` | `UTaskBase*` | Running task | `StartTask` / `FinishEndTask` |
| `AAICharacterBase.Vehicle`, `Home`, `TargetActor` | actor ptrs | Own car, home anchor, current target | Spawn / tasks |
| `AAICharacterBase.AICharacterInfoStruct` | `FAICharacterStruct` | Gender, ground type, `Name`, `CharacterTraits` | Spawn |
| `AAICharacterBase.MovementType`, `bIsParkingSpotCustomer`, `FuelAmount` | misc | Movement mode, parking, fuel need | Tasks |
| `AAICharacterBase.TotalHappy` / `TotalAngry` | int32 | Sit next to `TotalWorkTime`, `TotalMoneyEarnedForPlayer`, so probably employee stats, not customer mood (hypothesis). Not touched in Trace 2 | Unknown |
| `UTaskBase.TaskResult` (`ETaskResult`: `TaskSuccess`, `TaskFalse`, `TaskIgnore`), `RenownReason` (`ERenown_Reasons`) | enums | Task outcome and the popularity reason it reports | `FinishBeginTask(TaskState, FinishReason)` |
| `UTaskBase.LeftTime`, `WaitTime`, `TimeToAutoFInishTask`, `ShouldFinishOnGameLoad`, `TasksProgress`, `Assistant`, `bIsGoHomeTask` | misc | Patience timer (hypothesis), auto-finish, save flag, helper player | Task lifecycle; `SetShouldFinishOnGameLoad` on failure |
| `TakeProduct_Base_C` shopping list | BP vars | Products and shelves to visit | `GenerateShoppingList` (RNG `Chance Roll`), `TakeProduct` |
| `GoToCash_C.IsBlockingTaskResetByResetQueue` | bool | Guards the periodic queue reset (hypothesis) | Queue reset |
| `AInteractableActor` queue (`QueueType`, `IgnoreQueue`; `AddToQueue` / `LeaveQueue` / `ResetQueue`) | misc | Who waits at a building (register here) | `GoToCash_C:StartTask` |
| `ACashShop.bCustomerWaitingToBeServed`, `bMinigameActive`, `StrikeCounter` | bool/int32 | Register state (with `shop.md`) | Customer arrives, minigame start/cancel |
| `AGSSGameState.HappyAmount`, `PopularityLevel` (thresholds in `DTHappyAngryThreshold`) | int32 | **Global popularity counter** shown on the HUD | `UpdateHappyAngry(Count, Instigator, SourceOfRenown, HappyReason)` |
| `AGSSGameState.CashMoney`, `Strike` | float/int32 | Register earnings stat, cashier streak (economy doc) | `AddCashMoney` in `Task Result` |
| `AGSSWheeledVehicle.VehicleID` | `FGuid` | Vehicle identity (save use: hypothesis) | Spawn |
| `AGSSWheeledVehicle.Driver`, `StartPathPoint`, `EndPathPoint`, `CurrentPathPoints`, `CurrentSpline`, `VehicleMovementState` | misc | Route and driver | `PreStartDriving`, `StartDriving`, `FindPath` |
| `UNewVehicleMovementComponent.DriveState`, `CurrentSpeed` | enum, float | Drive state machine | Tick |
| `APathPoint.IsOccupied` / `IsExhausted` | bool | Reservation | `Start/StopReservePathPoint` |
| `ABackMask.LockDifficulty`, `AvailableLockPicks`, `HardLevel`, `bWasInteraction` | int32/float/bool | Trunk lock | BeginPlay roll, lockpicking |
| `ABackMask.ItemInventory` (`Slots`, `money`), `CollectiblesItemsInventory` | components | Trunk loot | `RandomAwards`, looting |

No `FRandomStream` or seed field exists anywhere in `GSS2.hpp`. The game most likely uses the global unseeded RNG (hypothesis), so clients cannot reproduce rolls by sharing a seed. Results must be replicated.

## Flow

### Spawn (trace 9.367-10.717 s, `AmericanPickup_BP_C` + `Customer_NBM_FE_07_C`; repeated at 12.451 s with `NewCar_08_BP_C` + `Customer_NBM_Ma_51_C`)

1. `AIManager_BP_C:TrySpawnVehicle` (S) on `AIManager_BP1`: entry. Caller not traced (`AISpawnPoint_BP_C:ReceiveTick` timer, hypothesis).
2. `AIManager:TrySpawnVehicle` (N): native body.
3. `AIManager:GenerateRandomTasks` → `AIManager:GenerateTasks` (N): roll the visit type and task list.
4. `AIManager:RandomCustomerVehicleAndCharacter` → `AIManager:RandomCharacter` (N): roll vehicle and character classes.
5. About 34 ms later (async soft-class load, hypothesis): `AI_Human_C:ReceiveBeginPlay` / `ReceivePossess`, `AIHumanBase_BP_C:UserConstructionScript`, `InventoryComponent:LoadGameBeginPlay` ×3, `AIHuman_NBM_Female_BP_C:ReceiveBeginPlay` → `AIHumanBase_BP_C:ReceiveBeginPlay`. `AIManager:SpawnAICharacter` never appears, even with the baseline keeping it, so it is called as plain C++.
6. Vehicle: `Wheel_BP_C:UserConstructionScript` ×4, then (for cars with a trunk) the BackMask roll (see below), then `<Car>_BP_C:ReceiveBeginPlay` → `00_Vehicle_C:ReceiveBeginPlay` → `SetupCarColors`, `SpawnMarkerPoint`; `00_Vehicle_C:VehicleStartSetup`, `VehicleInteractMode` (→ `GSSWheeledVehicle:VehicleInteractMode`), `EnableLamps`; `AIVehicleController_BP_C:ReceiveBeginPlay`.
7. `AI_Human_C:StartAI` (S) → `CharacterController:InitiativeTask` (N) → `GoToHome_C:InitializeTask` → `TaskBase:InitializeTask` → `GoToHome_C:StartTask` → `TaskBase:StartTask` → `CharacterController:StopInitiativeTask`.
8. Behaviour tree: `BTS_SearchTransport_C`, `BTS_CheckDriverState_C`, `BTT_MoveToVehicle_C:ReceiveExecuteAI`.
9. `BTT_MoveToVehicle_C:OnFail_…` → `Item:GetPathPoint` on `Home_C` → `PathPoint:StartReservePathPoint` → `AICharacterBase:SetMovementType`; a montage starts.
10. `AI_Human_C:StartAIEvent` → `StartAI` fires a second time (≈200 ms after the first).
11. `ANS_CarEnterWarp_C` notify (10.101) → `BTT_MoveToVehicle_C:OnBlendOut_…` → `VehicleEnteringFinished`, `SetTransforms`.
12. `GSSWheeledVehicle:PreStartDriving` → `00_Vehicle_C:StartDriving` → `GSSWheeledVehicle:StartDriving` (`EnableLamps`, `VehicleInteractMode`) → `NewVehicleMovementComponent:TryStartDriving`.
13. `BTT_Drive_C:ReceiveExecuteAI` → `00_Vehicle_C:FindAndGeneratePath` → `PathManager_BP_C:FindAndGeneratePath` → `PathfindingManager:FindPath` (spawns a `SplinelIneTraceActor_C`); `AICharacterBase:GetCurrentTask`.
14. `BTT_DrivingMode_C:ReceiveExecuteAI`: the car is now driving on its spline.

The first task is `GoToHome_C` even for a fresh customer, and the "home" is a `Home_C` actor near the spawn. In Trace 2 all 14 cars spawned with `GoToHome_C:InitializeTask` → `StartTask`, and the ones that despawned drove straight to an exit without stopping (`Customer_NBM_Ma_48_C` 8.300 → 98.737 s, the policeman 27.217 → 114.687 s). So a car whose only task is `GoToHome` is probably pass-by traffic, and station visitors get shop tasks via `GetNextTask` after `BTT_LeaveCar` (hypothesis; Trace 2's three station visitors spawned before the recording started).

### Task use by a player (fuel, 10.834-11.501 s)

`FuelPistol_C:PistolUse` → `TaskBase:StartAssistant` on `TakeFuel_C`; `PutDownPistol` → `TaskBase:StopAssistant`. A player assisting a customer task is a task-state change (details in `fuel.md`). The register uses the same call: `CashShop_BP_C:SimpleInteraction` → `TaskBase:StartAssistant` on the front customer's `GoToCash_C` (Trace 2, 102.137 s).

### Full visit ending in an angry checkout (Trace 2, `Customer_NBM_Ma_20_C` in `NewCar_02_BP_C`)

The player was meant to ignore a customer until a patience timeout. **That did not happen.** The customer waited about 20 s at the counter, then the player opened the register and left it mid-checkout, and the cancelled checkout made the task fail. In Trace 2 the tracer's baseline filter muted the spawn functions (`TrySpawnVehicle`, `StartAI`) and the native `TaskBase:StartTask` / `InitializeTask`, so only BP task calls are visible.

1. **Arrive** 31.801: `BTT_LeaveCar_C:ReceiveExecuteAI` → `00_Vehicle_C:StopDriving` → `GSSWheeledVehicle:StopDriving`, `00_Vehicle_C:StopVehicle` → `NewVehicleMovementComponent:TryStopDriving`, `00_Vehicle_C:ExitVehicle`. Exit montage ends 37.467 (`00_Vehicle_C:OnCompleted_…`).
2. **Walk in** 48.951: `BTT_MoveTo_C:OnSuccess_…`, `AIHumanBase_BP_C:RotateToTarget` → `GoRelaxCustomer_C:FinishBeginTask` → `TaskBase:FinishBeginTask` / `FinishEndTask`. In the same frame `GoToLotteryRelax_C` (Initialize, Start, FinishBegin) and `TakeLotteryTicket_C` (native FinishBegin/FinishEnd only) finish at once (no lottery on this save, hypothesis).
3. **Shop, drinks** 48.967: `TakeProduct_Base_C:InitializeTask` / `StartTask` on `TakeSoftDrink_C` → `GenerateShoppingList` → `Chance Roll` ×3 (**RNG**) → `PickValidShelves` → `PickSpecificShelf`.
4. At the shelf 54.334: `StartTask` runs again → `TryGetProductsFromShelf` → `InteractableActor:GetNumPeopleInQueue` (register) → `TakeProduct` ×2 → `Shelf:RemoveProduct` + `InventoryComponent:AddSoftItem` (stock change, see `shop.md`). Take montage ends 57.201; 59.334 `IsShoppingCompleted` → `RecheckShelves` → second shelf at 61.436.
5. **Next task** 66.419: `IsShoppingCompleted` → `TakeProduct_Base_C:FinishBeginTask` → `TaskBase:FinishBeginTask` → `AICharacterBase:GetNextTask` → `HandleVIPGoesToCash` → `FinishEndTask` → `TakeFood_C` starts (same steps; takes 3 items at 71.536).
6. **Queue** 76.519: `TakeFood_C` finishes → `GetNextTask` → `GoToCash_C:InitializeTask` → `StartTask` → `InteractableActor:AddToQueue` on `CashShop_BP_2`.
7. **Queue refresh**: every queued customer's `GoToCash_C:StartTask` → `AddToQueue` runs again in the same frame at 81.553, 89.553, 97.553, 105.553, 113.554 (an exact 8 s period: a shared timer, probably the register's queue reset; hypothesis). 81.553 also raises a HUD side notification (`GSS_Notification_Manager:CreateNotification`).
8. **At the counter** 82.153: `BTT_MoveTo_C:OnSuccess_…` → `GoToCash_C:StartTask` → `AddToQueue` → notification → `CashShop:PutProductByCustomer` → `CashShop_BP_C:OnCashShopRendering` → `CashShop:ShowProducts`. Ignored until 102.137 (about 20 s; 25.6 s since queueing). No patience-related call fires in that time.
9. **Player opens the register** 102.137: `CashShop_BP_C:SimpleInteraction` → `TaskBase:StartAssistant` (`GoToCash_C`) → `Item:SimpleInteraction` → minigame UI (`UI_UpdateProductCounters`, `UI_UpdateStrike`, ...). 102.254 `CashShop:SetHoldingItem`.
10. **Player leaves** 103.954 Escape; 105.054 `CashShop:CancelMinigame` (same frame as `InpActEvt_Interaction_F`) → `CashShop_BP_C:UI_EndOfMinigameNotification` → `AIHumanBase_BP_C:OnFinishedTask` → `AIHumanBase_BP_C:Task Result` → `GSSFunctionLibrary:LoadTaskIfNeeded` ×3, `VIPSubsystem:GetCurrentMapDLC`, `IsVIPBonusActive` → **`GSSGameState:AddCashMoney`** → **`GSSGameState:UpdateHappyAngry`** → `QuestChallengeManager:StatUpdated`, `Happy_Widget_C:OnHappyAngryUpdated`, `TestScalingWidget_C:UpdateHappy` ×3 (one per customer in the shop).
11. Same frame: `GoToCash_C:FinishBeginTask` → `TaskBase:FinishBeginTask` → `CashShop:OnBeginFinishTaskAICharacter` → notification → `TaskBase:SetShouldFinishOnGameLoad` → **`GoToCash_C:OnTaskFailure`** → `NBM_Head_ABP_C:OnStartDialogAnim_Event_0` (angry face/dialog). `TaskBase:StopAssistant` is never called.
12. Next customer moves up: 106.537 `Customer_NBM_Ma_57_C`'s `GoToCash_C:StartTask` → `PutProductByCustomer`.
13. **Leave** 107.337 `GoToCash_C:OnAnimEnd`; 107.820 `TaskBase:FinishEndTask` → `GoToHome_C:InitializeTask` → `StartTask`. 108.054 `CashShop:RemoveMinigameWidgetFromViewportAfterDelay`. The trace ends (120.7 s) before this customer reaches the exit.

Findings:

- **Anger here came from a player action, not a timer or RNG.** No RNG call sits between `CancelMinigame` and `OnTaskFailure`. The patience path (`LeftTime`, `AutoFinishTask`, `LeaveQueue`, `AICharacterBase:CalculateHappyAngry`, `GoToHome(FName Reason)`) never fired; it may run in the muted `TaskBase:TickObject` or outside UFunction calls (hypothesis).
- **The mood change is global, not per-customer.** `UpdateHappyAngry` changes `AGSSGameState.HappyAmount` / `PopularityLevel` and fires `OnHappyAngryUpdated`; per-customer widgets only redraw. `AddCashMoney` is still called on a failed checkout (amount unknown: 0 or the partly scanned total, hypothesis).
- **A failed `GoToCash` goes straight to `GoToHome`** after the angry animation (no `GetNextTask` seen). Whether it skips tasks left in `TaskList` is untested.
- **Product not found** (`Customer_NBM_Ma_10_C`, 91.553): `TakeProduct` → `AIHumanBase_BP_C:CustomerProductNotFound` → frustrated montage (`OnBlendOut_816CE…`) → `RecheckShelves` → another shelf at 96.570. No `UpdateHappyAngry` call.
- Walking customers also kick trash (`00_TrashItem_C:OnAiCharacterOverlap`), hit `TrashBin_Base_BP_C` overlaps and spawn dirt decals (`Dirty_Feet_C:ReceiveBeginPlay` at 76.769 / 77.053, via `SpawnDirtyActorByCustomer`, hypothesis). These are host-side world changes too.
- Every 60 s (44.884, 104.887): `ShiftsManager:NextShiftStartsCheck`, `Event_Thief_C:CustomEvent`, `Event_NewEmployee_C:CustomEvent_0` (game-hour random-event checks, hypothesis; belongs in a time doc).

### Patience (measured, `patience-unserved` run)

Read live with CoopProbe (`patience.lua`, every 2 s for 4 min 45 s) while nobody was served, with a GSSTracer trace of the same run. Defaults are the task classes' default objects; all fields are on `UTaskBase`.

| Task | `WaitTime` | `LeftTime` default | `TimeToAutoFInishTask` | `AcceptableRadious` | What `LeftTime` did |
|---|---|---|---|---|---|
| `GoToCash_C` (register queue) | 60 | 5 | 7 | 30 | Counts down 1/s from 60, but **every 8.000 s `GoToCash_C:StartTask` runs again for every queued customer in the same frame and resets it to 60**. It never went below ~52, so the three queued customers waited the full run |
| `TakeFuel_C` (pump) | 300 | 5 | 7 | 50 | At the pump: counted down 1/s from 300 with no reset, **passed 0 and reached -19 with nothing happening**. Second in line (`InLine`): stayed at 300 |
| `GoToHome_C` | 5 | 5 | 7 | 100 | Not a wait; 27 `FinishBeginTask(TaskIgnore)` as cars reached home |

**No customer gave up.** The trace has no `AutoFinishTask`, `LeaveQueue`, `LeaveFuelStation`, `AddReasonToStopTask`, `OnTaskFailure` or `UpdateHappyAngry` in the whole run; every `FinishBeginTask` was `TaskIgnore` from `GoToHome_C`. So on this build and save, waiting doesn't anger or remove customers: anger comes from a cancelled or failed checkout (Trace 2), not from a timeout. Why `TakeFuel_C` ignores its expired `LeftTime` is unknown (a setting, or a check that only runs on some event) *(hypothesis)*.

For co-op: there is no patience timer to sync. The host's queue refresh keeps resetting register patience, and replicas don't need `LeftTime`.

### Despawn (2.584 s `Customer_NBM_FE_12_C`; also 9.601 s and 10.034 s)

1. `ExitPoint_BP_C:BndEvt__StaticMesh_…_ComponentBeginOverlapSignature…` (S): the customer reaches the exit.
2. `SplinelIneTraceActor_C:DestroySelf` (route helper).
3. `AIHumanBase_BP_C:DestroySelf` (S).
4. `GoToHome_C:FinishBeginTask` → `TaskBase:FinishBeginTask` → `TaskBase:FinishEndTask` (N).
5. `GSSWayPoint:EndPlayAITargetPoint`, `NPC_MontageManager_BP_C:ReceiveEndPlay` → `DespawnSpawnedActosInHands`.
6. `AIHumanBase_BP_C:ReceiveDestroyed`.
7. `PathPoint:StopReservePathPoint` on `UnlimitedPoint_BP_C`.

Trace 2 shows 13 more despawns with the same order. For customers that used the register earlier, `TaskBase:FinishBeginTask` also calls `CashShop:OnBeginFinishTaskAICharacter` (28.817, 73.736, 77.686 s): the register stays bound to the customer's `OnBeginFinishTaskCharacter` delegate.

No vehicle destroy event is in either trace. The car is probably removed by `NewVehicleMovementComponent:TryDestroyActorOnRoadEnd` or with the driver (hypothesis).

### Trunk loot roll (12.484 s, `NewCar_08_MaskBack_C`, during step 6, before `NewCar_08_BP_C:ReceiveBeginPlay`)

1. `00_MaskBack_C:ReceiveBeginPlay` (S).
2. `BackMask:SetAvailableLockPicks`, `BackMask:SetLockDifficulty` (N).
3. `00_MaskBack_C:RandomAwards` (S) → `BackMask:AwardProduct` → `BackMask:AwardDecoration` → `00_MaskBack_C:RandomCards` (→ `GSSGameState:GetCollectibleItemsManager`) → `BackMask:AwardMoney` → `InventoryComponent:AddMoneyInventory` on `ItemInventory`.
4. Later: `00_MaskBack_C:UpdateVehiclePart` → `VehiclePart:UpdateVehiclePart`.

`AwardMoney(ChanceToGet, MinMoney, MaxMoney, out Money)` and `AwardProduct/AwardDecoration(ChanceToGet, MaxAmount, MaxCategory, out ItemClass[], out Amount[])` are the RNG sites. The `AmericanPickup_BP_C` spawn shows no BackMask calls, so not every car has a lootable trunk.

## Hook points

UE4SS `RegisterHook` gives pre/post callbacks but cannot cancel a call. Suppression needs a skip in the `ProcessLocalScriptFunction` / ProcessEvent path (GSSTracer already hooks these) or a game-side lever (hypothesis).

| Function | Pre/Post | Use |
|---|---|---|
| `AIManager:RandomCustomerVehicleAndCharacter` | post (host) | Read `OutVehicle` / `OutCharacter` soft classes for `SpawnCustomer` |
| `AIManager:GenerateRandomTasks` | post (host) | Read `OutOptymalizeType`, `OutbIsParkingSpotCustomer` |
| `AI_Human_C:StartAI` | post (host) | **Main spawn detection.** Pawn, vehicle and first task all exist here. Read `AICharacterBase.Vehicle`, `Home`, `TaskList`, `CurrentActiveTask`, transforms → broadcast `SpawnCustomer`. Fires twice per customer; dedupe by pawn |
| `00_MaskBack_C:RandomAwards` | post (host) | Read `ItemInventory`, `CollectiblesItemsInventory`, `LockDifficulty`, `AvailableLockPicks` → buffer, then send `TrunkLoot` after the car's `SpawnCustomer` |
| `TaskBase:StartTask` / `TaskBase:FinishBeginTask` / `TaskBase:FinishEndTask` | post (host) | Broadcast `CustomerTaskChanged` (task's `AICharacterBase` → netId) |
| `TaskBase:StartAssistant` / `StopAssistant` | post (host) | Task assistant changes (shared with `fuel.md`). `StopAssistant` does not fire on `CashShop:CancelMinigame`, so also watch the cancel |
| `AICharacterBase:GetNextTask` | post (host) | Read the new `CurrentActiveTask` (BP task `InitializeTask` hooks also work; the native one was muted in Trace 2) |
| `TakeProduct_Base_C:GenerateShoppingList` / `PickSpecificShelf` | post (host) | RNG shopping list and shelf choice; replicate only if replicas animate shelf visits |
| `InteractableActor:AddToQueue`, `LeaveQueue`, `CashShop:PutProductByCustomer` | post (host) | Queue order and "customer at the counter" (with `shop.md`) |
| `AIHumanBase_BP_C:Task Result` | post (host) | **Task outcome.** Args `TaskClass`, `RenownReason`, `TaskResult`, `money` → `CustomerTaskChanged` + mood |
| `GSSGameState:UpdateHappyAngry` | post (host) | **Popularity change.** Read `HappyAmount`, `PopularityLevel` → `PopularityState` |
| `GoToCash_C:OnTaskFailure` / `OnTaskSuccess` | post (host) | Checkout outcome (angry face / thanks anim on replicas) |
| `GSSGameState:UpdateHappyAngry`, `AddCashMoney` | skip (client) | Must only change on the host; clients apply `PopularityState` (needed only if a client replica's task ever reaches `Task Result`) |
| `CashShop:CancelMinigame` | request (client) | A client leaving the register sends a request; the host fails the task |
| `GSSWheeledVehicle:PreStartDriving` / `StartDriving` / `StopDriving` | post (host) | Broadcast `VehicleDriveState` |
| `AIHumanBase_BP_C:DestroySelf` | pre (host) | **Despawn detection.** Read identity before the actor dies → `CustomerDespawn` |
| `AIHumanBase_BP_C:ReceiveDestroyed` | pre (host) | Catch-all for other destroy paths |
| `AIManager_BP_C:TrySpawnVehicle` | skip (client) | **Client suppression.** Blocks the BP and native `AIManager:TrySpawnVehicle` if all callers go through the BP (hypothesis) |
| `AIManager:TrySpawnNoCarCustomer`, `TrySpawnVehicleForCustomerType`, `TrySpawnRvCustomer`, `SpawnVIPCustomer`, `SpawnTaskCustomer`, `SpawnPanickingCustomer` | skip (client) | Other spawn entries (none traced yet) |
| `UAIManager:SetMaxVehiclesOnMap(0)` | call (client) | Fallback lever if skipping is not possible (hypothesis: respected by `TrySpawnVehicle`) |
| `00_MaskBack_C:RandomAwards` | skip or overwrite (client) | Client replicas must not keep a local roll. Simplest: let it run, then overwrite from `TrunkLoot` |
| `ExitPoint_BP_C` overlap → `AIHumanBase_BP_C:DestroySelf` | skip (client) | Replicas wait for the host `CustomerDespawn` |
| `AI_Human_C:StartAI`, `PathfindingManager:FindPath`, `PathPoint:StartReservePathPoint` | skip (client) | Replicas run no AI, routing or reservations (if puppet mode is chosen) |
| `URushHourEvent:PickRandomHour`, `UTrafficManagerSubsystem:TryScheduleNextTrafficEvent` | skip (client) | Spawn-rate RNG; replicate `SelectedHour` / event IDs |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| When a customer spawns (timer, cap, traffic) | host | Suppress `TrySpawnVehicle` and every other spawn entry |
| Vehicle class, character class, visit type, task list | host | Spawn the replica from `SpawnCustomer` |
| Car colour (`SetupCarColors`) and appearance | host | Apply host values (random colour is a hypothesis) |
| Trunk loot, lock difficulty, lockpicks | host | Overwrite the local roll with `TrunkLoot` |
| Route (`FindPath`), path-point reservations | host | Nothing; follow transforms |
| Vehicle and customer movement | host | Interpolate transforms; AI off (hypothesis: puppet mode) |
| Task start / finish / result, patience, mood | host | Apply `CustomerTaskChanged` (UI, icons, anims) |
| Shopping list, shelf choice, products taken | host | Follow transforms; shelf stock comes from `shop.md` |
| Register queue order, who is at the counter | host | Apply `CustomerTaskChanged` / shop messages |
| Popularity (`HappyAmount`, `PopularityLevel`) and register money | host | Apply `PopularityState`; never run `UpdateHappyAngry` locally |
| Player assisting a task (pump, register) | host confirms a client request | Send request, apply result (with `fuel.md` / `interaction.md`) |
| Despawn | host | Suppress local exit overlap, destroy on `CustomerDespawn` |
| Rush hour and traffic events | host | Apply replicated values |
| Idle animations (`RollForRandomIdles`, `Handle Random Idles`) | local | Run locally; cosmetic only |

## Sync design (draft)

### Implemented: customer announcements (protocol 9, `game/customers/CustomerShare`)

- **Host:** a post hook on `AI_Human_C:StartAI` reads the controller's `Pawn`, the pawn's `Vehicle`, both class paths and transforms, and broadcasts `CustomerSpawn` with new ids from the entity id space. The second `StartAI` call is deduped by pawn, and a second passenger reuses the car's id.
- **Session start and joins:** the host scans existing `AI_Human_C` controllers when it starts hosting and sends every live customer to a joining player.
- **Despawn:** the host holds weak references and checks them twice a second; a destroyed customer or car sends `CustomerGone`. This covers every destroy path (exit overlap, road end) without hooking each one.
- **Movement (protocol 10):** the host streams `AiTransforms` for every tracked customer and car at 20 Hz.
- **Car replicas (`game/customers/replicas/CarReplicas`):** with `SuppressClientLogic=1` a client spawns each host car itself: the class is loaded with `KismetSystemLibrary:LoadClassAsset_Blocking` if needed, spawned deferred with `AutoPossessAI` set to Disabled (no AI driver), then the root's physics and `VehicleMovement` are turned off, and the host car's paint is applied: every colour and scalar override of `00_Vehicle_C.DynamicMaterial`, read by the host after `SetupCarColors` and set with `SetVectorParameterValue` / `SetScalarParameterValue` (protocol 11, `game/customers/replicas/CarPaint`). The replica is teleported to the interpolated host pose every frame and destroyed on `CustomerGone`. Without suppression the client keeps its own customers and shows no replicas.
- **The client's own customers go:** both games load the same save, so the customers a client already had sat exactly under the host's replicas (two cars with different random paint in one spot flickered). When a client starts showing replicas it calls `DestroySelf` on each of its own `AI_Human_C` customers and destroys their cars. Pawns derived from `Employee_Base_C` are never touched, on either side.
- **Customer replicas (protocol 12, `game/customers/replicas/WalkerReplicas`):** each host customer is spawned the same way (class, deferred, no AI controller). Its `CharacterMovement` tick is turned off, because a pawn without a controller gets its velocity zeroed every tick; instead the client writes the velocity of the interpolated movement into `CharacterMovement.Velocity` each frame, so the animation Blueprint plays walk and idle by itself. A customer whose host actor has `bHidden` set is hidden and loses collision on the client.
- **In cars (protocols 13-14, `game/customers/replicas/CustomerAnimState`):** the first test showed the replica standing in the driver's seat and jittering. A CoopProbe car watch (Shift+F4) on both machines showed why: the host's customers were **attached to their car** (`GetAttachParentActor`) from the end of the car-entry montage until they got out, with the anim Blueprint's flags the same as on the client. So the host sends "attached" as pose flag bit 1; the client points the replica's `Vehicle` at the replica car (the montage notifies read it), attaches the replica to it (`K2_AttachToActor`, keep world), stops teleporting it while seated, and detaches it when the flag clears. A third run showed the replica attached but still standing, with `bCarEnterFinished` false: on the host the car-entry task calls the anim Blueprint's `VehicleEnteringFinished(CurrentVehicle)` when the montage blends out, which the replica never gets. So seating also zeroes the replica's frozen `CharacterMovement.Velocity` (its last walking speed kept the legs moving). Calling `VehicleEnteringFinished(replica car)` on the replica set `bCarEnterFinished` but moved the replica to the world origin (a fourth run showed `pos=(0, 0, 0)` and the replica flickering), so the client now only sets the `bCarEnterFinished` flag (cleared on getting out) and keeps the seated replica on the host's seat pose every frame. The doors didn't open because montages were only sent for customers; the car's own montages (the vehicle has `EnteringCarMontage` / `LeavingCarMontage`) are now sent too and played on the replica car. A fifth run showed the real sitting state: on the host the anim Blueprint switches to `Vehicle=1 Ground=0` when the car-entry montage starts and keeps it while driving, while the replica stayed `Vehicle=0 Ground=1` (an earlier attempt copied `Vehicle` without clearing `Ground`, which flipped between states). Protocol 15 sends all three bools in the pose flags and writes them on the replica every frame, and the client skips the warp notifies `ANS_CarEnterWarp` (begin, tick, end) and `ANS_CarOrient` (tick) on replicas because they fight the host's pose. That fixed the jitter, but the replica still stood after the car-entry animation. A full dump of the seated customers' body anim instances on both machines (CoopProbe Shift+F6, `research/probe/2026-12-01_animdump_*`) showed `MovementType` 1 on the host and 0 on the replica: the AI calls `AICharacterBase:SetMovementType(Vehicle)` and the anim Blueprint copies the pawn's `MovementType` (`EMovementType`: walking 0, vehicle 1, flying 2) every update. Protocol 16 sends it in pose flag bits 5-6 and writes it on the replica pawn every frame. Seated customers on the host also have random idles disabled (`bRandomIdleDisabled`, misspelled `bRabdomIdleDisabled` on the female Blueprint) *(not copied yet)*. Every montage a customer starts (`PlayMontageCallbackProxy:CreateProxyObjectForPlayMontage` and `AnimInstance:Montage_Play`) is sent as `CustomerMontage` and played on the same mesh of the replica.
- **One-off animations:** the host hooks the animation Blueprint handlers `NPC_NBM_Female_AnimBp_C` / `NPC_NBM_Male_AnimBp_C` / `NPC_Ai_MasterAnimBp_C:OnStartActionAnim_Event_0` and `NBM_Head_ABP_C:OnStartDialogAnim_Event_0`, sends `CustomerAnim {id, kind, anim}`, and the client calls the same handler on the anim instances of its replica's `Mesh` and `Head_SMC`.
- **Tasks (protocol 17, `core/sync/CustomerTasks`, `game/customers/CustomerTaskRead`):** the host polls each tracked customer five times a second: the class of `CurrentActiveTask` ("None" between tasks), `TargetActor` mapped to an entity id (registers, pumps, shelves and bins are entities), the task's `Assistant` (only the host's pawn can serve for now, so any assistant is player 1) and `TaskResult`. A change in any of them is broadcast as `CustomerTask`; joining players get one per customer. Polling avoids hooking `TaskBase:StartTask` / `FinishBeginTask`, natives the game also calls from C++. The client keeps the latest per customer and derives a stage from the class name. Customers targeting one station are ordered by when they started targeting it, which gives the register queue. The host's verbose log prints each change with the target's object name, to confirm what `TargetActor` holds for each task.
- **HUD queue notifications (`game/customers/QueueNotifications`):** a client showing replicas sets the "Customer at [CASH REGISTER] xN" and "[FUEL] xN" side notifications to the host's counts (customers whose task is `GoToCash_C` or `TakeFuel_C`), since its own queues only hold the customer it is serving. The host sets its lines the same way while remote checkout is on: the game lowers its own count when a checkout ends at its register, so a customer a client served stayed in it (the host showed x3 while the client showed x2). VIP lines are left alone. The count goes through the native `SideNotification:UpdateNotification(InAmount, Condition)`, which sets `Amount` (or adds `InAmount` to it when `Condition` is true) and redraws the text; a first test wrote `Amount` and called `OnUpdateNotification`, and the line kept showing x1.
- **Not yet:** doors and lights, mood icons, held products and trunk loot. Clients don't act on the task state yet; serving host customers uses it next. The replica's own trunk still rolls loot locally.


Type numbers are left out to avoid clashes with `fuel.md` / `interaction.md`. Assign them in `docs/protocol.md`.

| Message | Dir | Channel | Fields |
|---|---|---|---|
| SpawnCustomer | H→all | reliable | `u32 netId`, `u32 vehicleNetId` (0 = no car), `str characterClass`, `str vehicleClass`, `u8 humanType`, `u8 optimizeType`, `u8 flags` (parkingSpot, VIP, noCar), `str homeActor`, `str spawnPoint`, `f32×3 charPos`, `f32×3 charRot`, `f32×3 vehPos`, `f32×3 vehRot`, `f32×3 carColor`, `u8 nTasks`, `nTasks × {str taskClass, str targetActor}` |
| CustomerTaskChanged | H→all | reliable | `u32 netId`, `u8 phase` (init, start, finishBegin, finishEnd, assistOn, assistOff), `str taskClass`, `u8 taskResult`, `u8 renownReason`, `str targetActor`, `u8 assistantPlayerId` |
| PopularityState | H→all | reliable | `i32 happyAmount`, `i32 popularityLevel`, `i32 delta`, `u8 renownReason`, `u32 sourceNetId` (0 = none). Sent after each host `UpdateHappyAngry`; also on join |
| VehicleDriveState | H→all | reliable | `u32 vehicleNetId`, `u8 event` (preStart, start, stop, exit), `u32 driverNetId`, `str startPathPoint`, `str endPathPoint` |
| AiTransform | H→all | unreliable-sequenced | `u32 netId`, `u32 seq`, `f64 time`, `f32×3 pos`, `f32×3 rot`, `f32 speed` (shared by cars and walkers, batched per tick) |
| CustomerDespawn | H→all | reliable | `u32 netId`, `u8 reason` (exit, roadEnd, other), `u8 alsoVehicle` |
| TrunkLoot | H→all | reliable | `u32 vehicleNetId`, `i32 lockDifficulty`, `i32 availableLockPicks`, `f32 money`, `u8 nItems`, `nItems × {str itemClass, i32 qty}`, `u8 nCollectibles`, `nCollectibles × {str class, i32 qty}` |
| SpawnRateState | H→all | reliable | `i32 rushHour`, `i32 currentTrafficEventId`, `i32 upcomingTrafficEventId`, `i32 maxVehiclesOnMap` |

- **netId:** mod-assigned. `AGSSWheeledVehicle.VehicleID` (`FGuid`) could map vehicles across save/load (hypothesis).
- **Join in progress:** a joining client needs one `SpawnCustomer` + `TrunkLoot` per live customer, plus the current task. That belongs to the save/JIP card.

## Open questions / next traces

- [ ] **Replica cars removed by the client's game.** In the first replica test the client's game destroyed 4 of 20 replica cars within 25 s (about one every 5 s), and `CarReplicas` showed them again until `CustomerGone`. Probably cars leaving through the road-end despawn (hypothesis). Log the pose when it happens; if it is the road end, stop re-showing a car the client's game removed.
- [ ] **Puppet vs. local AI (biggest).** Can a client spawn the replica through `SpawnAICharacterSynchronously` / `SpawnAICharacter` with host classes and tasks, keep `AI_Human_C` from running, and still play the car-entry warp and task montages? Or do replicas need pure transform puppets plus replicated montage events?
- [x] **Full customer visit trace:** Trace 2 shows leaving the car, `GetNextTask`, shopping, queueing, a checkout and the walk home (see Flow). Still missing: `TakeFuel_C` without player help, a successful payment, and the visitor's own exit/car departure.
- [x] **Checkout / paying trace:** `register-checkout-params.log` (15.932) has a paid checkout: `CashShop_BP_C:UI_EndOfMinigameNotification` → `OnFinishedTask` → `Task Result` → `AddMoney`, then `GoToCash_C:FinishBeginTask` → `CashShop:OnBeginFinishTaskAICharacter` and `GoToCash_C:OnTaskSuccess`. `UpdateHappyAngry` is +1 on success. `UAddMoneyGameAction` is not involved. Amounts are in `money.md`.
- [x] **Shopping in the store trace:** Trace 2 shows `GenerateShoppingList`, `TakeProduct`, `Shelf:RemoveProduct`, `CustomerProductNotFound`. `UDA_SpecificShoppingAITask` and `FindAndAddAsCustomer` were not seen.
- [x] **Angry customer leaving trace:** no patience timeout exists in practice (see Patience). Earlier note: Trace 2 caught anger from a cancelled checkout (`TaskFalse` via `GoToCash_C:OnTaskFailure`, then `UpdateHappyAngry`). A **patience timeout** is still untraced: queue a customer for 2+ min with `TaskBase:TickObject`, `AutoFinishTask`, `LeaveQueue`, `CalculateHappyAngry`, `GoToHome` unmuted, and log `LeftTime` / `WaitTime`.
- [ ] **`UpdateHappyAngry` arguments (success answered):** a served customer sends `Count=1`, `SourceOfRenown=SHOP_CUSTOMER_SERVED`, `HappyReason=None`, with the customer as `Instaginator`. The HUD then shows `CurrentHappy=46`, `MinHappy=15`, `HappyMax=50`, `HappyLevel=2` (`Happy_Widget_C:UpdateHappyAngry`). Still open: the values for a cancelled checkout (`WAITED_TOO_LONG`, or `SHOP_CUSTOMER_SERVED` with a negative count?).
- [ ] **`AddCashMoney` on a failed checkout:** amount (0, or the partly scanned total?). Economy doc.
- [ ] **8 s queue refresh (partly answered):** `GoToCash_C:StartTask` re-runs for every queued customer every 8.000 s and resets `LeftTime`, which is why register customers never time out. The caller is still unseen (`ResetQueue`? `IsBlockingTaskResetByResetQueue`). Replicas don't need it.
- [ ] **Pump patience:** why does `TakeFuel_C` let `LeftTime` go below 0 without leaving? Watch `TickObject` / `LeaveFuelStation` unmuted with a pump customer left for 6+ minutes.
- [ ] **Failure skips the plan?** Does a failed `GoToCash` drop remaining `TaskList` entries (no `GetNextTask` seen before `GoToHome_C`)?
- [ ] **Assistant after cancel:** `StopAssistant` never fired; is `UTaskBase.Assistant` left set?
- [x] **Tracer baseline mute** hid `TrySpawnVehicle`, `StartAI`, `TaskBase:StartTask` / `InitializeTask` in Trace 2. GSSTracer's `[Baseline] Keep` list now keeps them, and `register-checkout-params.log` shows two full spawns after a baseline (6.649 and 7.582: `TrySpawnVehicle` → `GenerateRandomTasks` → `RandomCustomerVehicleAndCharacter` → `ReceivePossess` → `StartAI` → `GoToHome_C:InitializeTask` / `StartTask`), matching the Spawn flow above.
- [ ] **Spawn caller:** trace with `AISpawnPoint_BP_C:ReceiveTick` / `SetTime` unmuted to confirm the timer and traffic-impact path.
- [x] **Why `AIManager:SpawnAICharacter` is missing:** not the baseline. It was on the never-mute list in `register-checkout-params.log` and still never appeared across two spawns, so the spawn path calls it as plain C++, not as a UFunction. A UFunction hook on it won't see customer spawns.
- [ ] **Vehicle removal:** confirm `TryDestroyActorOnRoadEnd` or another path.
- [ ] **Other spawn types:** no-car, VIP, RV, panicking, task customers, delivery trucks, police, party bus.
- [ ] **Trunk lockpicking / looting** (`BP_LockComponent_C`, `OpenMask`, `bWasInteraction`): who may loot, and how loot moves to a player's inventory (with `interaction.md`).
- [ ] **Skip mechanism:** confirm a `ProcessLocalScriptFunction` skip works for `AIManager_BP_C:TrySpawnVehicle` and `00_MaskBack_C:RandomAwards`, or whether `SetMaxVehiclesOnMap(0)` is enough.
- [ ] **Appearance:** whether `Customer_*` classes randomise meshes or hats at runtime (`SetChristmasHat`, `HatToWear`), and whether `SetupCarColors` is random.
- [ ] **Save/load:** `ShouldFinishOnGameLoad`, `bSaveByAISubsystem`; what the host save stores about live customers.

## Sources

- Trace 1: `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (spawns at 9.367 s and 12.451 s, despawns at 2.584 / 9.601 / 10.034 s, trunk roll at 12.484 s).
- Trace 2: `research/traces/2026-12-01_customer-visit-angry.log` (~120 s, level-2 save; `Customer_NBM_Ma_20_C` leaves car 31.801, shops 48.967-76.519, queues 76.519, at counter 82.153, register used 102.137, checkout cancelled and task failed 105.054, `GoToHome` 107.820; 14 car spawns, 13 exits, product not found 91.553).
- Patience run: `research/probe/2026-12-01_patience-unserved_probe-solo.log` (CoopProbe `patience.lua`) and `research/traces/2026-12-01_patience-unserved.log` (GSSTracer, nobody served for 4 min 45 s).
- Trace with argument values: `research/traces/2026-12-01_register-checkout-params.log` (spawns at 6.649 and 7.582 s with the baseline keeping spawn and task functions; paid checkout at 15.932 s).
- Headers: `research/dumps/build-22000268/CXXHeaderDump/GSS2.hpp` (`UAIManager`, `AAICharacterBase`, `ACharacterController`, `UTaskBase`, `UIteractableActorTask`, `AGSSWheeledVehicle`, `AAIVehicleController`, `UNewVehicleMovementComponent`, `APathfindingManager`, `APathPoint`, `AGSSWayPoint`, `AAISpawnPoint`, `ANoCarAISpawnPoint`, `AAIExitPoint`, `ABackMask`, `AVehiclePart`, `UInventoryComponent`, `UTrafficManagerSubsystem`, `URushHourEvent`, `UDA_SpecificShoppingAITask`, `AGSSNPAICharacterBase`, `AGSSNPAIManager`; structs `FTaskStruct`, `FAICharacterStruct`, `FCustomerShopTask`, `FSpecificShoppingTypeTask`).
- Headers (Trace 2 additions): `GSS2.hpp` (`AGSSGameState` happy/angry and cash fields, `ACashShop`, `AInteractableActor` queue, `UTaskCash`), BP `GoToCash.hpp`, `TakeProduct_Base.hpp`.
- Headers: `GSS2_enums.hpp` (`ECustomerType`, `EHumanType`, `EVehicleOptymalizeType`, `ETaskResult`, `ERenown_Reasons`, `EAIState`), `NopeAISystem.hpp` (`ANPAIManager`, `ANPAICharacterBase`).
- Headers (BP): `AIManager_BP.hpp`, `GSSAIManager_BP.hpp`, `GSSGameState_BP_AiManger.hpp`, `AIHumanBase_BP.hpp`, `AI_Human.hpp`, `00_Vehicle.hpp`, `00_MaskBAck.hpp`, `GoToHome.hpp`, `AISpawnPoint_BP.hpp`, `ExitPoint_BP.hpp`, `AIVehicleController_BP.hpp`, `NPAIManager_BP.hpp`, `Customer_NBM_FE_12.hpp`.
