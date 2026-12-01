# Customers & AI spawning (incl. trunk loot RNG)

> **Status:** draft.
> **Sources:** `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (Trace 1), dump build `research/dumps/build-22000268`.

## Summary

`UAIManager` (BP `AIManager_BP_C`, a component on the game state) picks a random vehicle, character and task list, then spawns a customer car with an AI driver. The driver runs a task chain (`UTaskBase` subclasses such as `GoToHome_C`, `TakeFuel_C`) through a behaviour tree, and despawns when it reaches an `ExitPoint_BP`. Every step is driven by local RNG and timers. Co-op therefore needs the host to make every spawn, task, loot and despawn decision, and clients to show replicas without running their own spawner.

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
| `AAICharacterBase.MovementType`, `bIsParkingSpotCustomer`, `FuelAmount`, `TotalHappy` / `TotalAngry` | misc | Movement mode, parking, fuel need, mood | Tasks |
| `UTaskBase.TaskResult`, `LeftTime`, `WaitTime`, `TasksProgress`, `Assistant`, `bIsGoHomeTask` | misc | Task state, patience timer, helper player | Task lifecycle |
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
5. About 34 ms later (async soft-class load, hypothesis): `AI_Human_C:ReceiveBeginPlay` / `ReceivePossess`, `AIHumanBase_BP_C:UserConstructionScript`, `InventoryComponent:LoadGameBeginPlay` ×3, `AIHuman_NBM_Female_BP_C:ReceiveBeginPlay` → `AIHumanBase_BP_C:ReceiveBeginPlay`. `AIManager:SpawnAICharacter` never appears in the trace (muted or called outside a UFunction, hypothesis).
6. Vehicle: `Wheel_BP_C:UserConstructionScript` ×4, then (for cars with a trunk) the BackMask roll (see below), then `<Car>_BP_C:ReceiveBeginPlay` → `00_Vehicle_C:ReceiveBeginPlay` → `SetupCarColors`, `SpawnMarkerPoint`; `00_Vehicle_C:VehicleStartSetup`, `VehicleInteractMode` (→ `GSSWheeledVehicle:VehicleInteractMode`), `EnableLamps`; `AIVehicleController_BP_C:ReceiveBeginPlay`.
7. `AI_Human_C:StartAI` (S) → `CharacterController:InitiativeTask` (N) → `GoToHome_C:InitializeTask` → `TaskBase:InitializeTask` → `GoToHome_C:StartTask` → `TaskBase:StartTask` → `CharacterController:StopInitiativeTask`.
8. Behaviour tree: `BTS_SearchTransport_C`, `BTS_CheckDriverState_C`, `BTT_MoveToVehicle_C:ReceiveExecuteAI`.
9. `BTT_MoveToVehicle_C:OnFail_…` → `Item:GetPathPoint` on `Home_C` → `PathPoint:StartReservePathPoint` → `AICharacterBase:SetMovementType`; a montage starts.
10. `AI_Human_C:StartAIEvent` → `StartAI` fires a second time (≈200 ms after the first).
11. `ANS_CarEnterWarp_C` notify (10.101) → `BTT_MoveToVehicle_C:OnBlendOut_…` → `VehicleEnteringFinished`, `SetTransforms`.
12. `GSSWheeledVehicle:PreStartDriving` → `00_Vehicle_C:StartDriving` → `GSSWheeledVehicle:StartDriving` (`EnableLamps`, `VehicleInteractMode`) → `NewVehicleMovementComponent:TryStartDriving`.
13. `BTT_Drive_C:ReceiveExecuteAI` → `00_Vehicle_C:FindAndGeneratePath` → `PathManager_BP_C:FindAndGeneratePath` → `PathfindingManager:FindPath` (spawns a `SplinelIneTraceActor_C`); `AICharacterBase:GetCurrentTask`.
14. `BTT_DrivingMode_C:ReceiveExecuteAI`: the car is now driving on its spline.

The first task is `GoToHome_C` even for a fresh customer, and the "home" is a `Home_C` actor near the spawn. So `GoToHome` probably means "drive along the route to/from the station", and the shop tasks from `TaskList` run after arrival via `GetNextTask` (hypothesis; this trace ends before arrival).

### Task use by a player (fuel, 10.834-11.501 s)

`FuelPistol_C:PistolUse` → `TaskBase:StartAssistant` on `TakeFuel_C`; `PutDownPistol` → `TaskBase:StopAssistant`. A player assisting a customer task is a task-state change (details in `fuel.md`).

### Despawn (2.584 s `Customer_NBM_FE_12_C`; also 9.601 s and 10.034 s)

1. `ExitPoint_BP_C:BndEvt__StaticMesh_…_ComponentBeginOverlapSignature…` (S): the customer reaches the exit.
2. `SplinelIneTraceActor_C:DestroySelf` (route helper).
3. `AIHumanBase_BP_C:DestroySelf` (S).
4. `GoToHome_C:FinishBeginTask` → `TaskBase:FinishBeginTask` → `TaskBase:FinishEndTask` (N).
5. `GSSWayPoint:EndPlayAITargetPoint`, `NPC_MontageManager_BP_C:ReceiveEndPlay` → `DespawnSpawnedActosInHands`.
6. `AIHumanBase_BP_C:ReceiveDestroyed`.
7. `PathPoint:StopReservePathPoint` on `UnlimitedPoint_BP_C`.

No vehicle destroy event is in the trace. The car is probably removed by `NewVehicleMovementComponent:TryDestroyActorOnRoadEnd` or with the driver (hypothesis).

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
| `TaskBase:StartAssistant` / `StopAssistant` | post (host) | Task assistant changes (shared with `fuel.md`) |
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
| Player assisting a task (pump, register) | host confirms a client request | Send request, apply result (with `fuel.md` / `interaction.md`) |
| Despawn | host | Suppress local exit overlap, destroy on `CustomerDespawn` |
| Rush hour and traffic events | host | Apply replicated values |
| Idle animations (`RollForRandomIdles`, `Handle Random Idles`) | local | Run locally; cosmetic only |

## Sync design (draft)

Type numbers are left out to avoid clashes with `fuel.md` / `interaction.md`. Assign them in `docs/protocol.md`.

| Message | Dir | Channel | Fields |
|---|---|---|---|
| SpawnCustomer | H→all | reliable | `u32 netId`, `u32 vehicleNetId` (0 = no car), `str characterClass`, `str vehicleClass`, `u8 humanType`, `u8 optimizeType`, `u8 flags` (parkingSpot, VIP, noCar), `str homeActor`, `str spawnPoint`, `f32×3 charPos`, `f32×3 charRot`, `f32×3 vehPos`, `f32×3 vehRot`, `f32×3 carColor`, `u8 nTasks`, `nTasks × {str taskClass, str targetActor}` |
| CustomerTaskChanged | H→all | reliable | `u32 netId`, `u8 phase` (init, start, finishBegin, finishEnd, assistOn, assistOff), `str taskClass`, `u8 taskResult`, `str targetActor`, `u8 assistantPlayerId` |
| VehicleDriveState | H→all | reliable | `u32 vehicleNetId`, `u8 event` (preStart, start, stop, exit), `u32 driverNetId`, `str startPathPoint`, `str endPathPoint` |
| AiTransform | H→all | unreliable-sequenced | `u32 netId`, `u32 seq`, `f64 time`, `f32×3 pos`, `f32×3 rot`, `f32 speed` (shared by cars and walkers, batched per tick) |
| CustomerDespawn | H→all | reliable | `u32 netId`, `u8 reason` (exit, roadEnd, other), `u8 alsoVehicle` |
| TrunkLoot | H→all | reliable | `u32 vehicleNetId`, `i32 lockDifficulty`, `i32 availableLockPicks`, `f32 money`, `u8 nItems`, `nItems × {str itemClass, i32 qty}`, `u8 nCollectibles`, `nCollectibles × {str class, i32 qty}` |
| SpawnRateState | H→all | reliable | `i32 rushHour`, `i32 currentTrafficEventId`, `i32 upcomingTrafficEventId`, `i32 maxVehiclesOnMap` |

- **netId:** mod-assigned. `AGSSWheeledVehicle.VehicleID` (`FGuid`) could map vehicles across save/load (hypothesis).
- **Join in progress:** a joining client needs one `SpawnCustomer` + `TrunkLoot` per live customer, plus the current task. That belongs to the save/JIP card.

## Open questions / next traces

- [ ] **Puppet vs. local AI (biggest).** Can a client spawn the replica through `SpawnAICharacterSynchronously` / `SpawnAICharacter` with host classes and tasks, keep `AI_Human_C` from running, and still play the car-entry warp and task montages? Or do replicas need pure transform puppets plus replicated montage events?
- [ ] **Full customer visit trace:** arrival at the station, `GetNextTask`, `TakeFuel_C` without player help, paying, leaving. Today's trace only shows spawn-and-drive-off and exit.
- [ ] **Checkout / paying trace:** `UTaskCash`, `CashShop_BP`, money flow into `UAddMoneyGameAction`.
- [ ] **Shopping in the store trace:** `UDA_SpecificShoppingAITask`, `FindAndAddAsCustomer`, `CustomerProductNotFound`, `AShelf` use.
- [ ] **Angry customer leaving trace:** `GoToHome(FName Reason)`, `FinishBeginTask` with `TaskFalse`, `LeftTime`, `CalculateHappyAngry`, `TotalAngry`.
- [ ] **Spawn caller:** trace with `AISpawnPoint_BP_C:ReceiveTick` / `SetTime` unmuted to confirm the timer and traffic-impact path.
- [ ] **Why `AIManager:SpawnAICharacter` is missing** from the trace (baseline mute, or not called via a UFunction).
- [ ] **Vehicle removal:** confirm `TryDestroyActorOnRoadEnd` or another path.
- [ ] **Other spawn types:** no-car, VIP, RV, panicking, task customers, delivery trucks, police, party bus.
- [ ] **Trunk lockpicking / looting** (`BP_LockComponent_C`, `OpenMask`, `bWasInteraction`): who may loot, and how loot moves to a player's inventory (with `interaction.md`).
- [ ] **Skip mechanism:** confirm a `ProcessLocalScriptFunction` skip works for `AIManager_BP_C:TrySpawnVehicle` and `00_MaskBack_C:RandomAwards`, or whether `SetMaxVehiclesOnMap(0)` is enough.
- [ ] **Appearance:** whether `Customer_*` classes randomise meshes or hats at runtime (`SetChristmasHat`, `HatToWear`), and whether `SetupCarColors` is random.
- [ ] **Save/load:** `ShouldFinishOnGameLoad`, `bSaveByAISubsystem`; what the host save stores about live customers.

## Sources

- Trace: `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (spawns at 9.367 s and 12.451 s, despawns at 2.584 / 9.601 / 10.034 s, trunk roll at 12.484 s).
- Headers: `research/dumps/build-22000268/CXXHeaderDump/GSS2.hpp` (`UAIManager`, `AAICharacterBase`, `ACharacterController`, `UTaskBase`, `UIteractableActorTask`, `AGSSWheeledVehicle`, `AAIVehicleController`, `UNewVehicleMovementComponent`, `APathfindingManager`, `APathPoint`, `AGSSWayPoint`, `AAISpawnPoint`, `ANoCarAISpawnPoint`, `AAIExitPoint`, `ABackMask`, `AVehiclePart`, `UInventoryComponent`, `UTrafficManagerSubsystem`, `URushHourEvent`, `UDA_SpecificShoppingAITask`, `AGSSNPAICharacterBase`, `AGSSNPAIManager`; structs `FTaskStruct`, `FAICharacterStruct`, `FCustomerShopTask`, `FSpecificShoppingTypeTask`).
- Headers: `GSS2_enums.hpp` (`ECustomerType`, `EHumanType`, `EVehicleOptymalizeType`, `ETaskResult`, `EAIState`), `NopeAISystem.hpp` (`ANPAIManager`, `ANPAICharacterBase`).
- Headers (BP): `AIManager_BP.hpp`, `GSSAIManager_BP.hpp`, `GSSGameState_BP_AiManger.hpp`, `AIHumanBase_BP.hpp`, `AI_Human.hpp`, `00_Vehicle.hpp`, `00_MaskBAck.hpp`, `GoToHome.hpp`, `AISpawnPoint_BP.hpp`, `ExitPoint_BP.hpp`, `AIVehicleController_BP.hpp`, `NPAIManager_BP.hpp`, `Customer_NBM_FE_12.hpp`.
