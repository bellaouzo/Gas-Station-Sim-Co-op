# Customers & AI spawning (incl. trunk loot RNG)

> **Status:** syncing. Clients show the host's customers and cars as inert replicas (spawn, gone, poses, paint, montages, one-off animations, task state) and skip their own spawning, and they can serve host customers at the register and the pump. Clients skip their own trunk loot and exit points (2026-12-03) and get the host's trunks instead, looting them through the host (`TrunkShare`, untested in game). Popularity follows the host through the field mirror. Still to do: claiming the host's customer while a client serves it, car lamps and per-customer mood icons, and litter from replicas.
> **Sources:** `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (Trace 1), `research/traces/2026-12-01_customer-visit-angry.log` (Trace 2), `research/traces/2026-12-01_register-checkout-params.log`, the patience run, bytecode `research/dumps/build-22000268-full/bytecode/`, headers `research/dumps/build-22000268/CXXHeaderDump/`.
> **Needed by:** the Customers & AI cards, including "Host keeps a customer waiting while a client checks it out".

## Summary

`UAIManager` (BP `AIManager_BP_C`, a component on the game state) picks a random vehicle, character and task list, then spawns a customer car with an AI driver. The driver runs a chain of `UTaskBase` tasks (`GoToHome_C`, `GoRelaxCustomer_C`, `TakeProduct_Base_C`, `GoToCash_C`, `TakeFuel_C`) through a behaviour tree and despawns at an `ExitPoint_BP`. Every step uses local RNG and timers, and a finished task runs `AIHumanBase_BP_C:Task Result`, which pays and changes the global popularity. So the host makes every spawn, task, loot, mood and despawn decision, and clients show replicas without running their own spawner. That part ships; see "Implemented" below.

## Classes

| Class | Kind | Role |
|---|---|---|
| `UAIManager` (`/Script/GSS2.AIManager`) | native | Spawner: random vehicle, character and tasks, spawn limits, task chances |
| `AIManager_BP_C` (`/Game/Blueprints/Managers/AIManager_BP`) | BP | Overrides `TrySpawnVehicle`, `GenerateCustomerTask`, `GenerateVehicleTask`, `SetupDeliveryCars`. Instance `AIManager_BP1` on `GSSGameState_BP_AiManger_C` |
| `AAISpawnPoint` / `AISpawnPoint_BP_C` | native / BP | Spawn timer (`MinTime`, `MaxTime`), traffic impact, `ExitPoint` |
| `AAIExitPoint` / `ExitPoint_BP_C` | native / BP | Overlap box that destroys a car and its riders |
| `Customer_NBM_*_C` | BP | The customer pawn. Parents `AIHuman_NBM_Female_BP_C` / `AIHuman_NBM_Male_BP_C`, `AIHumanBase_BP_C`, `AAICharacterBase`. Appearance is in class defaults |
| `ACharacterController` / `AI_Human_C` | native / BP | Customer AI controller: `StartAI`, `InitiativeTask`, `StopInitiativeTask` |
| `UTaskBase`, `UGSSTask`, `UIteractableActorTask` | native | Task bases. `GoToHome_C` is the first task of every customer |
| `GoRelaxCustomer_C`, `GoToLotteryRelax_C`, `TakeLotteryTicket_C` | BP tasks | First steps after leaving the car |
| `TakeProduct_Base_C` (`TakeSoftDrink_C`, `TakeFood_C`) | BP tasks | Shopping: `GenerateShoppingList` (`Chance Roll`), `PickValidShelves`, `PickSpecificShelf`, `TakeProduct` |
| `UTaskCash` / `GoToCash_C` | native / BP | Queue at the register and pay. `OnTaskSuccess`, `OnTaskFailure`, `OnAnimEnd` |
| `TakeFuel_C` | BP task | Queue at a pump (`fuel.md`) |
| `ACashShop` / `CashShop_BP_C` | native / BP | Register (`shop.md`) |
| `Happy_Widget_C`, `TestScalingWidget_C` | BP widgets | HUD popularity bar; one mood widget per customer (`UpdateHappy`) |
| `AGSSWheeledVehicle` / `00_Vehicle_C` (`AmericanPickup_BP_C`, `NewCar_08_BP_C`, ...) | native / BP | Customer car: `Driver`, path points, parts, `ItemInventory` (`vehicles.md`) |
| `AAIVehicleController` / `AIVehicleController_BP_C`, `UNewVehicleMovementComponent` | native / BP | Car AI and spline driving |
| `APathfindingManager` / `PathManager_BP_C`, `APathPoint`, `AGSSWayPoint` | native / BP | Road graph, reservations, walk targets |
| `ABackMask` / `00_MaskBack_C` (`NewCar_08_MaskBack_C`, ...) | native / BP | Trunk; rolls loot at BeginPlay |
| `UInventoryComponent` | native | Item slots and money of trunk, car and character |
| `UTrafficManagerSubsystem`, `URushHourEvent` | native | Traffic events and rush hour (spawn rate) |
| `AGSSNPAIManager` / `GSSAIManager_BP_C`, `AGSSNPAICharacterBase` | native / BP | Separate "NopeAISystem" NPCs, not customers (hypothesis) |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `UAIManager.MaxVehiclesOnMap`, `ChanceFuel` / `ChanceRepair` / `ChanceCarWash`, `*Percent`, `ValidCustomerShopTasks` | int32, floats, array | Caps and task chances | Upgrades, `ResetFrequenceOfTasks` (hypothesis) |
| `UAIManager.VehiclesToSpawn`, `VIPVehicles`, `NBM_NormalCharactersToSpawn`, ... | soft class arrays | Spawn pools | Static / DLC |
| `AAISpawnPoint.MinTime` / `MaxTime` | float | Spawn interval window | `SetTime`, traffic impact |
| `UTrafficManagerSubsystem.CurrentTrafficEventID` / `UpcomingTrafficEventID`, `URushHourEvent.SelectedHour` | int32 | Spawn-rate events | Game time, `PickRandomHour` (RNG) |
| `AAICharacterBase.TaskList` (0x0668), `CurrentActiveTask` (0x0648) | array, `UTaskBase*` | Plan and running task | Spawn, `GetNextTask`, `FinishEndTask` |
| `AAICharacterBase.Vehicle`, `Home`, `TargetActor`, `MovementType`, `FuelAmount` | misc | Own car, home anchor, current target, walk/vehicle, fuel wanted | Spawn and tasks |
| `UTaskBase.Assistant` (0x0040) | `ACharacter*` | Who serves this task (player or employee) | `StartAssistant`; `StopAssistant` (only the nozzle calls it) |
| `UTaskBase.TaskResult` (0x0071), `RenownReason`, `LeftTime`, `WaitTime`, `ShouldFinishOnGameLoad` | misc | Outcome, popularity reason, patience | Task lifecycle |
| `GoToCash_C.IsBlockingTaskResetByResetQueue` | bool | Guards the periodic queue restart (hypothesis) | Queue restart |
| `URenownPopularity.RenownProgress` (0x60), `RenownLevel` (0x78) | int32 | **Global popularity** on the HUD; the object is `URenownSubsystem.RenownPopularity` | `UpdateHappyAngry(Count, Instaginator, SourceOfRenown, HappyReason)`, `RenownSubsystem:HandleRenownChange` |
| `AGSSGameState.HappyAmount`, `PopularityLevel` | int32 | Legacy: stay 0 and 1 at runtime (CoopProbe, 2026-12-03); only the save conversion reads them | none |
| `AGSSGameState.CashMoney` | float | Register earnings stat (`money.md`) | `AddCashMoney` in `Task Result` |
| `00_Vehicle_C.DynamicMaterial` | material | Random car paint | `SetupCarColors` (RNG) |
| `ABackMask.LockDifficulty`, `AvailableLockPicks`, `ItemInventory`, `CollectiblesItemsInventory` | misc | Trunk lock and loot | BeginPlay roll, `OpenMask` |

No `FRandomStream` or seed exists in `GSS2.hpp`; the game uses the global RNG (hypothesis), so results are replicated, not seeds.

## Flow

### Spawn (Trace 1 at 9.367 s; `register-checkout-params.log` 6.649 and 7.582 s)

1. `AISpawnPoint_BP_C:ReceiveTick` only sets the next tick interval with `RandomFloatInRange(MinTime, MaxTime)` (bytecode). No Blueprint calls `TrySpawnVehicle`, so the native spawn point tick calls `AIManager_BP_C:TrySpawnVehicle(SpawnPoint)` (hypothesis, strong), which calls the native `AIManager:TrySpawnVehicle`.
2. `AIManager:GenerateRandomTasks` / `GenerateTasks`, then `RandomCustomerVehicleAndCharacter` / `RandomCharacter` roll the visit, the task list and the classes.
3. About 34 ms later (async class load, hypothesis): `AI_Human_C:ReceivePossess`, `AIHumanBase_BP_C:ReceiveBeginPlay`, the car's wheels, the trunk roll, `00_Vehicle_C:ReceiveBeginPlay` (`SetupCarColors`, `SpawnMarkerPoint`), `VehicleStartSetup`. `AIManager:SpawnAICharacter` is called as plain C++ and never shows as a UFunction.
4. `AI_Human_C:StartAI`, then `CharacterController:InitiativeTask` starts `GoToHome_C`. `StartAI` fires a second time about 200 ms later.
5. `BTT_MoveToVehicle_C` gets the driver in (`ANS_CarEnterWarp_C` notify, `VehicleEnteringFinished`), then `GSSWheeledVehicle:PreStartDriving`, `StartDriving`, `BTT_Drive_C:ReceiveExecuteAI`, `PathfindingManager:FindPath`, `BTT_DrivingMode_C:ReceiveExecuteAI`.

A car whose only task is `GoToHome_C` is pass-by traffic; station visitors get shop tasks through `GetNextTask` after `BTT_LeaveCar_C` (hypothesis).

### A visit (Trace 2, `Customer_NBM_Ma_20_C`)

1. **Arrive** 31.801: `BTT_LeaveCar_C:ReceiveExecuteAI`, `00_Vehicle_C:StopDriving`, `00_Vehicle_C:ExitVehicle`.
2. **Walk in** 48.951: `GoRelaxCustomer_C` and the lottery tasks finish at once.
3. **Shop** 48.967 to 76.519: `TakeProduct_Base_C:GenerateShoppingList` (`Chance Roll`, RNG), `PickSpecificShelf`, `TakeProduct`, `Shelf:RemoveProduct`, `InventoryComponent:AddSoftItem`, then `AICharacterBase:GetNextTask` starts `TakeFood_C`. A missing product runs `AIHumanBase_BP_C:CustomerProductNotFound` and picks another shelf, with no popularity change.
4. **Queue** 76.519: `GoToCash_C:StartTask`, `InteractableActor:AddToQueue`. Every 8.000 s `GoToCash_C:StartTask` runs again for every queued customer in one frame. No Blueprint calls `InteractableActor:ResetQueue` or the task's `StartTask` from outside its own ubergraph, so this timer is native.
5. **Counter** 82.153: `CashShop:PutProductByCustomer`, `CashShop:ShowProducts`.
6. **Checkout**: `CashShop_BP_C:SimpleInteraction` calls `StartAssistant` on the front customer's `GoToCash_C`, then the minigame. Paid (`register-checkout-params.log` 15.932): `UI_EndOfMinigameNotification`, `AIHumanBase_BP_C:OnFinishedTask`, `Task Result` (`AddCashMoney(12.32)`, `UpdateHappyAngry(Count=1, SHOP_CUSTOMER_SERVED)`, `GSSPlayerState:AddMoney`), then `GoToCash_C:FinishBeginTask` and `OnTaskSuccess`. Cancelled (Trace 2, 105.054): `CashShop:CancelMinigame`, `Task Result`, `GoToCash_C:OnTaskFailure` (angry dialog), then `GoToHome_C`. `TaskBase:StopAssistant` never runs.
7. **Leave**: `GoToCash_C:OnAnimEnd`, `TaskBase:FinishEndTask`, `GoToHome_C:StartTask`.

Anger came from the cancelled checkout, not a timer or RNG. `Task Result` also covers fuel and garage income (`AddFuelMoney`, `AddGarageMoney`) and employee skill multipliers (bytecode).

### Patience (measured, `patience-unserved` run)

| Task | `WaitTime` | What `LeftTime` did |
|---|---|---|
| `GoToCash_C` | 60 | Counts down 1/s but the 8 s `StartTask` restart sets it back to 60; never below about 52 |
| `TakeFuel_C` | 300 | Counted down at the pump past 0 to -19 with nothing happening |
| `GoToHome_C` | 5 | Not a wait |

No customer gave up in 4 min 45 s: no `AutoFinishTask`, `LeaveQueue`, `OnTaskFailure` or `UpdateHappyAngry`. `TakeFuel_C`'s Blueprint never reads `LeftTime` or calls `AutoFinishTask`; only the native `TaskBase:TickObject` could act on it. There is no patience timer to sync.

### Despawn (Trace 1 at 2.584 s; 13 more in Trace 2)

`ExitPoint_BP_C:BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature` runs the exit's ubergraph, which (bytecode) broadcasts `OnVehicleFinishTrace`, calls `DestroySelf` on every actor attached to the car (the riders), and `K2_DestroyActor` on the car and its `VehiclesParts`. The rider's `AIHumanBase_BP_C:DestroySelf` finishes `GoToHome_C`, ends the waypoint and montage manager, and `PathPoint:StopReservePathPoint` frees the road node. `NewVehicleMovementComponent:TryDestroyActorOnRoadEnd` is a second path that never showed in a trace.

### Trunk loot (Trace 1 at 12.484 s, before the car's BeginPlay)

`00_MaskBack_C:ReceiveBeginPlay` sets `BackMask:SetAvailableLockPicks` / `SetLockDifficulty`, then `00_MaskBack_C:RandomAwards` calls `BackMask:AwardProduct`, `AwardDecoration`, `RandomCards` and `AwardMoney` (the RNG sites) and fills `ItemInventory`. Not every car has a lootable trunk. Opening it (`00_MaskBack_C:OpenMask`, which enters the trunk's ubergraph; the split between events is a hypothesis) pays the loot money with `GSSPlayerState:AddMoney`, adds cards with `CollectiblesInventoryComponent:AddCollectibleCard` and exports the items (`InventoryComponent:ExportInventoryItems`).

## Hook points

UE4SS can't cancel a call; `HookRegistry::block` skips Blueprint functions in `ProcessLocalScriptFunction` and natives in ProcessEvent. A native called from Blueprint bytecode can't be skipped; block its Blueprint caller (ADR 0002).

| Function | Pre/Post | Use |
|---|---|---|
| `AI_Human_C:StartAI` | post (host) | **Shipped**: spawn detection in `CustomerShare`. Fires twice per customer (deduped by pawn) and for employees (filtered out) |
| `PlayMontageCallbackProxy:CreateProxyObjectForPlayMontage`, `AnimInstance:Montage_Play` | post (host) | **Shipped**: `CustomerMontage` for customers and their cars |
| `NPC_NBM_Female_AnimBp_C:OnStartActionAnim_Event_0`, `NPC_NBM_Male_AnimBp_C:OnStartActionAnim_Event_0`, `NPC_Ai_MasterAnimBp_C:OnStartActionAnim_Event_0`, `NBM_Head_ABP_C:OnStartDialogAnim_Event_0` | post (host) | **Shipped**: `CustomerAnim` |
| `ANS_CarEnterWarp_C:Received_NotifyBegin` / `Received_NotifyTick` / `Received_NotifyEnd`, `ANS_CarOrient_C:Received_NotifyTick` | block (client) | **Shipped**: the warps fight the host's seated pose |
| `AIManager_BP_C:TrySpawnVehicle`, `AIManager:TrySpawnVehicleForCustomerType`, `TrySpawnNoCarCustomer`, `TrySpawnRvCustomer`, `SpawnVIPCustomer`, `SpawnTaskCustomer`, `SpawnPanickingCustomer` | block (client) | **Shipped**: `ClientAuthority` |
| `AIHumanBase_BP_C:Task Result` | block (client, replicas) | **Shipped**: `RemoteCheckout` sends the result as `CheckoutResult`; the host calls `OnFinishedTask` and `FinishBeginTask` (`CheckoutHost`) |
| `GoToCash_C:StartTask`, `OnTaskSuccess`, `OnTaskFailure`; the `TakeFuel_C` task functions | block (client, replicas) | **Shipped**: `CheckoutClient`, `FuelClient` |
| `CashShop_BP_C:CanBeInteractable`, `GSSFunctionLibrary:HasAllowPlayerAndCustomer` | pre / post (client) | **Shipped**: lets the register serve a replica |
| `TaskBase:StartAssistant`, `StopAssistant` | call (host) | **Shipped** (`CheckoutHost`, protocol 26): the client's puppet is the assistant while that client checks the customer out (the Serve action) |
| `ExitPoint_BP_C:BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature` | block (client) | Planned: the client's exit trigger destroys replica cars and riders |
| `00_MaskBack_C:RandomAwards` | block (client) | **Shipped** (`ClientAuthority`): replica trunks roll nothing. The host reads its trunks by polling instead of a post hook (see "Implemented: trunk loot") |
| `00_MaskBack_C:OpenMask` | block (client, replicas) / pre (host) | **Shipped** (`TrunkShare`): a client's open waits for the host's leave; the host marks a trunk its own player opened as looted |
| `GSSGameState:UpdateHappyAngry` | none (popularity) / post (host, mood face) | **Shipped** for the value: field mirror of `RenownPopularity.RenownProgress` / `RenownLevel` (`MirrorTables.cpp`), refreshed with `UpdateHappyAngry(0)`. Planned: a host post hook for the face over the customer (`satisfaction.md`) |
| `AIHumanBase_BP_C:ReceiveTick` | block (client, replicas) | Only if replicas litter (see the open questions). It is the Blueprint caller of `AICharacterBase:SpawnTrashByCustomer` |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| When and what spawns (timer, cap, classes, task list) | host | Skip every spawn entry (shipped); show replicas from `CustomerSpawn` (shipped) |
| Car paint and setup | host | Apply the host's paint and `VehicleOptymalizeType` (shipped) |
| Movement, routes, reservations | host | Follow `AiTransforms`; no AI controller, physics or vehicle movement (shipped) |
| Montages, action and dialog animations, seated state | host | Play them on the replica (shipped) |
| Task, target, assistant, result | host | Read `CustomerTask` (shipped): queue order, HUD queue counts |
| Checkout and fuelling outcome, money, popularity | host | Run the minigame locally on a staged replica, skip `Task Result`, send `CheckoutResult` (shipped). The host pays and finishes the task |
| Who serves a customer | host | Ask with the Serve action when a checkout starts and stops (shipped, protocol 26). The host sets the client's puppet as the task's assistant, or refuses if the host player, an employee or another client serves it |
| Popularity (`RenownPopularity.RenownProgress`, `RenownLevel`) | host | Field mirror row in `MirrorTables.cpp` (protocol 25, on with `CopyHostValues`); the client then calls `UpdateHappyAngry` with a count of 0 to redraw the HUD. Moods, tips and complaints: `satisfaction.md` |
| Trunk loot, lock difficulty, lockpicks | host | Skip the local roll, write the host's trunk onto the replica (`TrunkLoot`), loot through the host (action 80) and report lock changes (action 81). Shipped, untested in game |
| Despawn | host | Destroy on `CustomerGone` (shipped). Planned: skip the local exit overlap |
| Car lamps, horn, per-customer mood widget | host | Planned: call forwarding (`ADDING.md`) |
| Rush hour, traffic events | host | Nothing: they only change the spawn rate, which only the host uses |
| Idle animations (`RollForRandomIdles`) | local | Cosmetic, rolled on each side. Nothing to copy: `bRandomIdleDisabled` is recomputed every animation update, and seated customers can't play them (see "Random idles") |

## Sync design

### Implemented: customers (protocols 9 to 17, 21, 22; `game/customers/`, `core/sync/CustomerRoster`, `core/sync/CustomerTasks`)

Wire formats are in `docs/protocol.md`.

- **Announce (`CustomerShare`):** a post hook on `AI_Human_C:StartAI` sends `CustomerSpawn` (classes, transforms, paint, car setup) with ids from the entity id space; a second passenger reuses the car's id. The host scans existing customers when it starts hosting and sends every live one to a joiner. A customer can reach `StartAI` before its `Vehicle` is set (2026-12-10 host log: two of 46 customers "on foot" on a map with no walk-in spawn point; one drove to a pump). Clients then showed it seated in mid-air with no car. So every 0.5 s the host checks the customers it announced on foot, and once one has a `Vehicle` (or sits attached to a `GSSWheeledVehicle`) it sends that customer's `CustomerSpawn` again with the car (`CustomerRoster::add_vehicle`, once per customer). A client that knew the customer on foot adds the car replica and seats it. Why `Vehicle` was late is open (hypothesis: the car's class was still loading).
- **Gone:** the host keeps weak references. The 20 Hz pose send looks at every one, so a destroyed customer or car sends `CustomerGone` in the tick that finds it; a check twice a second covers the time without clients. This covers every destroy path.
- **Movement:** `AiTransforms` at 20 Hz in packets of at most 40 poses, interpolated 100 ms behind. A customer seated in its car (pose bit 1) is left out while its car's pose goes out in the same tick and it still sits where it last went out with the car (within 1 cm and 1 degree, same flags, at least once a second); the host keeps it in the same packet as its car. The client takes the seat from the last packet that had both and adds the customer's pose from the car's (`core::SeatSkip`, `core::SeatFollow`). A car the host's game jumps more than 4 m (or teleports with `TeleportToLocation`) also goes out in a reliable `AiSnap`, and the client places it there at once (`vehicles.md`). A pose whose flags changed goes out at once and again on the next two sends (`core::FlagPoseGate`, and `SeatSkip` for a seat), since the packets are unreliable and a pose that stands still isn't sent again for a second.
- **Replicas (`replicas/CarReplicas`, `WalkerReplicas`):** spawned deferred with `AutoPossessAI` off. Cars lose physics and `VehicleMovement` and get the host's paint (`CarPaint`). Walkers get no `CharacterMovement` tick; the client writes the interpolated velocity so the anim Blueprint walks and idles. A hidden host customer is hidden without collision.
- **Placing replicas (client, every frame):** moving an actor is a game call that also moves all its parts, so a replica is only moved when it has to be. A car is moved when its interpolated pose differs from the one shown (0.05 cm, 0.02 degrees); whether this game moved it is read from its root component's `RelativeLocation` / `RelativeRotation` and compared with what they read right after the last move (2 cm, 2 degrees), with no refresh on a timer. A seated customer is attached to its car and rides with it: it is moved only when its seat in the car changes by 0.5 cm or 0.5 degrees (getting in, shifting) and every 0.5 s. Replicas more than 50 m from the local player's pawn are moved about 30 times a second and past 100 m about 20 times, on staggered frames (`core::PlaceStride`); below 45 fps everything moves every frame.
- **Seated customers (`CustomerAnimState`):** pose flags carry "attached to its car" (bit 1), the anim Blueprint's `Vehicle` / `Ground` / `bCarEnterFinished` (bits 2-4) and the pawn's `MovementType` (bits 5-6). The client attaches the replica to the replica car, checks these every frame and writes any that differ (montage notifies can change them), and zeroes its velocity while seated. Calling `VehicleEnteringFinished` on a replica moved it to the world origin, so only the flag is set. Raw data: `research/probe/2026-12-01_carwatch_*`, `2026-12-01_animdump_*`.
- **Random idles (read from the anim Blueprints' bytecode and baked state machines, `NPC_NBM_Male_AnimBp` and `NPC_NBM_Female_AnimBp`, CUE4Parse export):** every `BlueprintUpdateAnimation` copies the pawn's `MovementType`, then sets `Ground` / `Vehicle` from it (walking: `Ground`, `bInCar` off; vehicle: `Vehicle`, and `bInCar` once `bCarEnterFinished`). So the copied `Ground` / `Vehicle` bits are overwritten by what `MovementType` says. The `Main` state machine enters `Cars` on `bInCar` and leaves it on `Ground`. `Cars` is only the seat pose (a sequence, or the motorbike pose with hand IK); the random idles live in `waitingIdles` (female: `WaitingIdles`) under `Movement`, so a customer in `Cars` never plays one, on either side. `Handle Random Idles` sets `bRandomIdleDisabled` (female: `bRabdomIdleDisabled`) to `bTurning_0 || bTalkingOnPhone || Montage_IsPlaying || bAnyLayerActive` on every update, where `bTurning_0` means the actor's yaw changed since the last update. It stops the idle timer and ends a running idle; an idle starts on its own bool (`bHeadScratch`, ...), which `RollForRandomIdles` sets every 15 to 30 s while the customer isn't walking. A value written from outside is replaced before the state machine reads it, so there is nothing to copy. In the anim dump both seated (`MovementType` 1) customers had the same flag on host and client. The other 8 were attached to their car with `MovementType` 0 on the host, so they were in `Movement` on both sides. Their host flag came from `bTurning_0` with values that didn't change between the two dumps 2 s apart, so their animation wasn't updating.
- **The client's own customers:** the save brings back the customers a client had. `CustomerReplicas` calls `DestroySelf` on every non-employee `AI_Human_C` pawn and destroys its car while showing replicas: every second for the first 10 s, then every 10 s.
- **Tasks:** the host polls `CurrentActiveTask`, `TargetActor`, the task's `Assistant`, `TaskResult` and `FuelAmount` ten times a second and sends `CustomerTask` on change (`TaskReader`: a task class's name is kept per class, and a customer whose fields are what they were is done after reading them). Polling avoids hooking natives the game also calls from C++.
- **Speech bubbles and missing products (protocol 33):** a replica's dialog replay also calls `WBP_3D_Dialog_C:OnCharacterDialogStart` on its `Dialog3D` widget, since the bubble and voice listen to the pawn's dialog event, which the head's anim Blueprint replay doesn't reach (`customer-visit-angry.log` 105.054). `AIHumanBase_BP_C:CustomerProductNotFound` is a forwarded call row on `Target::Customers` (`CallForward`, `CustomerLookup`), replayed on the replica so the missing-product icon shows. The frustrated montage already came through `CustomerMontage`.
- **Queue notifications (`QueueNotifications`):** both sides set the register and fuel side notifications to the host's counts through `SideNotification:UpdateNotification`, as soon as a task changes (`CustomerTasks::revision`) and every 0.5 s. A client also sets the car wash and garage lines, counting a host customer once its car is in a wash station or on a lift (`maintenance.md`, "HUD line, client"). The register and fuel lines count only customers the host marks `arrived` in `CustomerTask`, as the game's own lines do: a `TakeFuel_C` task once its `TriggeredNotification` is set (the task's own flag for having added its line), a `GoToCash_C` task once its `StartTask` has run (a post hook on the host; the game reruns it every 8 s for a customer in line, so one already queued at the start of a session counts within 8 s). Counting from when the task was given ran the lines ahead of the game's. A line is set only when its `Amount` differs from the count; the game's own `CreateNotification(bShow)` adds or takes one with `UpdateNotification(+-1, Condition=true)` and removes the line below 1 (`RemoveOrCreateNotification` in the exe), so on the host a set follows only when the counts disagree.
- **`SideNotification.Amount`:** native `int32` at 0x294, written by `UpdateNotification`, which also redraws the "xN" text and returns the new amount. `Side_Notification_WBP_C` has its own unused variable with the same name (`Amount_0`, 0x318, never written by its bytecode). `Prop` used to match names without their number and walk from the subclass up, so it read that variable: every line read 0 after every set, on both sides (`HUD notification for fuel read 0 again after it was set to 1 (now 0)`, logs 2026-12-10), and the lines were set again every 0.5 s. The screen was right all along, since the native call had landed, and a repeat set only redraws the same text (`Construct` plays the slide-in animation; `OnUpdateNotification` is an empty event). `Prop` now prefers an exact name match.

### Implemented: serving host customers (protocols 18, 21, 22; `game/shop/checkout/`)

- **Register:** `CheckoutHost` polls each register's `GetCurrentUser` and sends `CheckoutBasket`. `CheckoutClient` stages the replica as a queued customer of its own register (`StagedCustomer`, `StationQueue`), keeps it at the head of the queue and runs the game's minigame. Its `Task Result` is skipped and sent as `CheckoutResult`; the host checks the customer is still there and not served by the host player or an employee, then calls `OnFinishedTask` and `FinishBeginTask`. While the checkout runs, the client's puppet is the customer's `Assistant` on the host (the Serve action, protocol 26).
- **Pump:** `FuelClient` gives the replica its car, puts it in the pump's queue and lets the fuel cap start the minigame; the host finishes `TakeFuel_C` with the fuel renown reason. The price still comes from the client's game.

### Implemented: trunk loot (message 190, actions 80 and 81; `game/customers/TrunkShare`, `TrunkContents`, `core/sync/TrunkSync`)

Runs with `[Sharing] ShareCustomers`. Not tested in game yet, and the protocol version and `docs/protocol.md` are not updated yet.

What the static sources say (bytecode `00_MaskBack_C`, `BP_Lockpicking_C`, `Picklock_C`, `BP_LockComponent_C`; headers `GSS2.hpp`, `CollectibleItems.hpp`, `BP_LockComponent.hpp`):
- The trunk is the child actor of `AGSSWheeledVehicle.MaskBack`. Its loot is `ABackMask.ItemInventory` (items in `Slots`, money in `money`) and `ABackMask.CollectiblesItemsInventory` (`CollectibleSlots`, `FCollectiblesSlotStruct` of 0xA0 bytes). The lock is in two places: `ABackMask.LockDifficulty` / `AvailableLockPicks` and the Blueprint's `BP_LockComponent` (`LockDifficulty`, `AvailableLockPicks`, `Locked?`). `RandomAwards` writes `BP_LockComponent_C.LockDifficulty`, and `BP_Lockpicking_C` changes `AvailableLockPicks` and `Locked?` while a player picks.
- **Cards:** `00_MaskBack_C:RandomCards` is only called from `RandomAwards` (`vcall RandomCards` appears nowhere else), and its body runs `CollectibleItemsManager:RandomCards`. With `RandomAwards` blocked, the client trace `2026-12-03_client-replica-rolls.log` has 29 skipped `RandomAwards` and no `00_MaskBack_C:RandomCards` or `GSSGameState:GetCollectibleItemsManager` at all, so the card roll no longer runs on clients either. Nothing extra is blocked for it.
- **Opening:** both the lockpick minigame (`BP_Lockpicking_C`) and the pick tool (`Picklock_C`, a chance roll from `CalcChanceToOpenMask`) end in `00_MaskBack_C:OpenMask(Opened)`. Its ubergraph pays `InventoryComponent.money` with `GSSPlayerState:AddMoney`, adds the cards to the player's `CollectiblesItemsInventory` (`AddCollectibleCard`), moves the items with `ExportInventoryItems` into a `GSSCharacterBase.ItemInventory`, and shows `WBP_LootPanel_C`. What `Opened = false` does is in `vehicles.md` ("Implemented: a client's failed trunk pick"), read from the bytecode; the lockpicking trace below checks it.
- The host reads the trunk after the car's `AI_Human_C:StartAI`, which comes after the trunk's `ReceiveBeginPlay` and `RandomAwards` (Trace 1 12.484 s; `pc-order-and-delivery.log` 16.089 s), so no hook on `RandomAwards` is needed.

How it works:
- **Host:** it reads a car's trunk on the first three polls (0.5 s apart) after the car appears, on the tick after something touched it (`OpenMask` on this machine, its own player leaving the lockpick minigame, actions 80 to 82), and in a sweep of every trunk each 5 s, and broadcasts `TrunkLoot` when it differs from what clients last got. Picks the host's own player uses inside the minigame reach clients with the sweep or when the minigame is left. A car is announced before its first `TrunkLoot` because `TrunkShare` ticks after `CustomerShare`. Joiners get every trunk after their `CustomerSpawn` snapshot. A trunk that was looted is sent as `looted` with nothing in it, whatever the game left behind.
- **Client:** keeps the host's trunks by car id and writes each one onto the replica car's trunk: `CleanInventory`, `AddSoftItem` per item, `money`, both lock values, and the cards. A card is added with `AddCollectibleCard` using the `CollectibleCardStruct` of the card class's defaults, since only the class goes over the wire *(hypothesis: the defaults hold the full card)*. A replica car spawned anew gets its trunk written again. `CustomerGone` forgets the car.
- **Looting (action 80, entity = car id):** on a client, `OpenMask(Opened = true)` on a replica's trunk is skipped and sent to the host. The host grants each trunk once: only when it still holds something and was not looted by its own player (a pre hook on `OpenMask` marks those) or by another client. It empties its own trunk without paying anyone and answers. On Accepted, the client calls `OpenMask(true)` itself, which goes through once, so the game pays the client's player from the replica: money through `AddMoney`, which reaches the shared wallet as one `MoneyDelta`, cards and items into that player's own inventories. Then the host's next poll sends the trunk as looted to everyone. Denied or TimedOut shows a toast and the trunk stays shut. A failed pick, `OpenMask(false)`, is action 82 (`vehicles.md`, "Implemented: a client's failed trunk pick").
- **Lockpicking (action 81, args `u32 picks`, `u8 locked`):** after a written trunk's `BP_LockComponent` lock changes on a client (picks used, lock opened), the client reports it once per change. The host merges it so picks only go down and an open lock stays open, writes its own trunk, and its poll sends the result to everyone.

Wire layout of `TrunkLoot` (190, host to clients, reliable): `u32 vehicle`, `i32 maskDifficulty`, `i32 maskPicks`, `i32 lockDifficulty`, `i32 lockPicks`, `bool locked`, `bool looted`, `f32 money`, `u8 n` items `{str class, i32 amount}`, `u8 n` cards `{str class, i32 amount}`. Rejected: no vehicle, money not finite or outside 0 to 1,000,000, a lock value outside -1 to 1000, an entry with no class or an amount below 1.

**Level trunks (the tutorial's, quest 24).** `MainGame_Q_24_O_02_PickFirstLock_C` binds `GlobalEventSubsystem.OnMaskOpened` and finishes when the opened mask is `QuestMask`, `/Game/Maps/Demo_map_Environment.Demo_map_Environment:PersistentLevel.MuscleCar_MaskBack3_8`. That actor is a `MuscleCar_MaskBackFake_C` (a `00_MaskBack_C` child) placed in the level, not on a car, so `TrunkShare` didn't know it, a client's pick opened only the client's copy (empty, since `RandomAwards` is skipped there) and the host's objective never heard of it. What the bytecode says (`00_MaskBack_C` ubergraph, read from the pak):
- `OpenMask(true)` shows `WBP_LootPanel_C`, broadcasts `OnMaskOpened(self)` at the end, sets the mask's picks and difficulty to 0, pays `ItemInventory.money` with `AddMoney` and empties it, exports the items into `GetGSSPlayerCharacter().ItemInventory` and the cards into that character's collection. For a `MuscleCar_MaskBackFake_C` it first runs `CleanInventory` and `AddSoftItem(Decoration_DustBowlPainting_C, 1)`: the painting for quest 25 comes from the open itself, whatever the trunk held.
- `ReceiveBeginPlay` rolls (`RandomAwards`) only when `GSSGameInstance.bIsGameLoading` is false. `MuscleCar_MaskBackFake_C:SimpleInteraction` returns false; its `DisplayInteractionInfo` only shows the mesh as a highlight.

How it works:
- **Host:** every 5 s it registers each live `BackMask` that was loaded with its level (`RF_WasLoaded`) and isn't a host customer car's trunk as an entity, so it has the same path and id on every machine. Its trunk goes out as `TrunkLoot` like a car's, with the entity id as `vehicle` (one id space), and joiners get it.
- **Client:** writes the host's trunk onto its copy as for a replica car. A successful pick (`OpenMask(true)`) is skipped and sent as action 80 with the entity id.
- **Host on action 80:** opens each level trunk once (`TrunkHost::grant_open`, also when it holds nothing, since the tutorial trunk adds its painting during the open). It takes the trunk's cards out, calls `OpenMask(true)` on its own copy, so its `OnMaskOpened` fires (quest 24 finishes on the host) and the money goes into the shared wallet, removes the loot panel from its own screen, and takes back the items the open gave its player (`RemoveSoftItem`, what its `ItemInventory` gained). The reply carries those items and the cards (`u8 n {str class, u32 amount}` twice).
- **Client on Accepted:** adds the items to its own character's `ItemInventory` (`AddSoftItem`) and the cards to its collection, marks its copy looted and shows a toast. The host's next poll sends the trunk as looted to everyone.
- **Host's own pick:** runs as before; the pre hook marks it looted and the poll shuts it everywhere.
- Logs (`[GSSCoop/trunks]`): host `level trunk MuscleCar_MaskBack3_8 is entity N; its loot and lock are the host's`, `opened MuscleCar_MaskBack3_8 here for another player: items Decoration_DustBowlPainting_C x1, cards nothing`, `player N picked level trunk N; opened it here for them`; client `trunk of car N opened here; asking the host for its loot`, `got the level trunk's loot from the host: items Decoration_DustBowlPainting_C x1, 0 of 0 cards`.
- *Hypotheses:* that the character's `ItemInventory` is the warehouse inventory `WarehouseShare` shares (then the painting goes out and comes back through the warehouse sync and ends up there once); that `RemoveSoftItem` takes a decoration back out. Untested in game.

Not covered: quitting the minigame with Escape empties a replica trunk's items only on that client; the host's own lockpick minigame isn't told when a client used picks mid-game; who sees the loot panel is local.

### Planned messages

| Message | Dir | Channel | Fields |
|---|---|---|---|
| Popularity (or a field mirror) | H to all | reliable | `i32 happyAmount`, `i32 popularityLevel`; on change and on join |

### Implemented: hits (protocol 36, action 161; `game/customers/CustomerHits`, `core/sync/CustomerHit`)

- **Before:** a client's thrown product or bag hit its replica, whose `AIHumanBase_BP_C:ReceiveAnyDamage` ran there alone: the reaction montage and line played only on the thrower's screen, and the host's customer never knew.
- **Client:** blocks `ReceiveAnyDamage` on replicas of host customers and sends the damage as action 161 (at most one per customer every 0.25 s, since a rolling item hits many times).
- **Host:** `GameplayStatics:ApplyDamage(customer, damage)` with no instigator, causer or damage type, so its own `ReceiveAnyDamage` runs and the montage and dialog go out as usual. *Hypothesis:* that the ubergraph reacts the same without a `DamageCauser`.
- **Logs** (`[GSSCoop/customers]`): client `hit customer N (D damage); the host's customer reacts`, host `player N hit customer N (D damage)`.

## Open questions / next traces

- [ ] **Trace: replica cars removed by the client's game** (`vehicles.md`). Static cause: `ExitPoint_BP_C`'s overlap destroys any car touching it and calls `DestroySelf` on its riders, and replica cars keep collision. `CarReplicas` then respawns the car at once inside the trigger until `CustomerGone` arrives. Steps: host and client with customers shown, client stands where pass-by traffic leaves the map for 2 minutes, GSSTracer on the client. Pass: every client log line `car N was removed by this game; showing it again` matches an `ExitPoint_BP_C:BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature` on the client at the same time. Then add that function to `ClientAuthority`.
- [ ] **Trace: assistant while a client serves** (blocks "Host keeps a customer waiting while a client checks it out"). Only `FuelPistol_C` calls `TaskBase:StopAssistant`; the register Blueprint never does, and `CheckoutHost` ignores a result when `Assistant` is set. Steps: client starts checking out a host customer; the host presses E on the same register; then the client finishes. Watch on the host `TaskBase:StartAssistant` (argument `Instaginator`), `CashShop_BP_C:CanBeInteractable`, `GSSFunctionLibrary:HasAllowPlayerAndCustomer`, `CashShop:CancelMinigame`, and read `UTaskBase.Assistant` before and after. Also try `StartAssistant` with the client's puppet as `Instaginator` from the Lua console (hypothesis: the puppet is a `PlayerCharacter_BP_C`) and see whether the host register then refuses the customer.
- [ ] **Trace: why a customer's `Vehicle` can be unset at `StartAI`** (see Announce). Steps: host only, GSSTracer on `AI_Human_C:StartAI`, `AIManager:TrySpawnVehicleForCustomerType` and `00_Vehicle_C:ReceiveBeginPlay`; spawn several fuel and shopping customers with Host tools and wait for a host log line `was announced on foot but is in car`. Read the pawn's `Vehicle` at each `StartAI` call. Pass: the late customer's car `ReceiveBeginPlay` comes after its first `StartAI`, or another order explains it.
- [x] **Trace: do replicas litter?** No (`rng.md`, `2026-12-03_client-replica-rolls.log`): 0 trash or footprints in 300 s on the client. (`maintenance.md`). Replicas have no controller but still tick `AIHumanBase_BP_C:ReceiveTick`, whose ubergraph calls `AICharacterBase:SpawnTrashByCustomer` and `SpawnDirtyActorByCustomer`. Steps: host and client, station open, 5 minutes near the shop. Count `Dirty_Feet_C:ReceiveBeginPlay` and new `00_TrashItem_C` on each side. Pass: the client spawns none of its own.
- [ ] **Trace: delivery drivers and `remove_local_customers`** (`vehicles.md`). `AIHumanBase_BP_C:IsDeliveryClass_Helper` exists, so drivers are customer-type pawns (hypothesis: controlled by `AI_Human_C`). If so, a client's own order truck is destroyed by the sweep within a second, and the host's trucks are announced as customers. Steps: client orders one product on the PC; watch the client log for `removed 1 of this game's own customers` when the truck arrives, and `AI_Human_C:StartAI` for the driver on the host.
- [ ] **Trace: trunk lockpicking and looting** (checks "Implemented: trunk loot"). Steps: lockpick a customer's trunk on the host, then fail one on purpose, then lockpick one on a client. Put `00_MaskBack_C:OpenMask`, `GSSPlayerState:AddMoney` and `InventoryComponent:ExportInventoryItems` under `[Params] Functions`. Watch `BP_LockPickingComponent_C` events, `BP_Lockpicking_C:OpenLock`, `CollectiblesInventoryComponent:AddCollectibleCard`, `00_Vehicle_C:VehicleAlarm`, `GoToHome`. Answers: the value of `Opened` on success and failure, which inventory gets the items (the warehouse or the player's own), whether the game clears the trunk's `money` after a loot, and what a failed pick does to the customer.
- [x] **Puppet vs local AI:** puppets. Replicas have no AI controller, and montages, animations and the seated state come from the host (`replicas/`).
- [x] **Full visit, checkout, shopping and anger traces:** see Flow. Anger comes from a cancelled checkout, not a timeout.
- [x] **8 s queue restart:** native (no Blueprint caller). Clients block `GoToCash_C:StartTask` on replicas (`CheckoutClient`).
- [x] **Spawn caller:** the native spawn point tick; the Blueprint only randomises the tick interval.
- [x] **`AIManager:SpawnAICharacter`:** called as plain C++, so a UFunction hook never sees spawns.
- [x] **Vehicle removal:** `ExitPoint_BP_C` destroys the car, its parts and riders (bytecode). The host catches any path with its weak-reference check.
- [x] **Other spawn types:** every `AIManager` spawn entry is skipped on clients (`ClientAuthority`), and walk-ins ship. Delivery trucks, police and the bus are in `vehicles.md` and `quests.md`. VIP, RV and panicking replicas are untested in game.
- [x] **Skip mechanism:** `HookRegistry::block` works for `AIManager_BP_C:TrySpawnVehicle` (ADR 0002). `00_MaskBack_C:RandomAwards` still runs on replicas.
- [x] **Appearance:** `SetupCarColors` is random (`RandomFloatInRange`, `RandomIntegerInRange`) and its result ships (`CarPaint`). Customer meshes are class defaults; the construction script only sets the master pose.
- [x] **Save/load:** the host's save holds `UGSSSaveGame.SavedAICharacters` (`save.md`); a joiner loads it and removes those customers. `bSaveByAISubsystem` belongs to the NopeAISystem NPCs, not customers.
- [x] **Hour-tick events** (`quests.md`): `ShiftsManager:NextShiftStartsCheck`, `Event_Thief_C:CustomEvent` and `Event_NewEmployee_C:CustomEvent_0` are skipped on clients (`ClientAuthority`). The thief spawns no pawn; its note reaches clients as `ThiefLoot` (`quests.md`, "Implemented: the thief's note"). The other events are in `quests.md`.

### Deferred

- `UpdateHappyAngry` and `AddCashMoney` values for a cancelled checkout: the host's game computes them; clients only need the resulting popularity.
- Pump patience past 0 and whether a failed `GoToCash_C` drops the rest of `TaskList`: host-only behaviour that reaches clients through `CustomerTask`.
- Rush hour and traffic event values: they only drive the spawner, which runs on the host.
- `SetChristmasHat` (native, no Blueprint caller): a seasonal cosmetic.

## Sources

- Trace 1: `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (spawns 9.367 and 12.451 s, despawns 2.584 / 9.601 / 10.034 s, trunk roll 12.484 s).
- Trace 2: `research/traces/2026-12-01_customer-visit-angry.log` (about 120 s; visit 31.801 to 107.820 s, 14 spawns, 13 exits).
- Arguments: `research/traces/2026-12-01_register-checkout-params.log` (spawns 6.649 and 7.582 s, paid checkout 15.932 s).
- Patience: `research/probe/2026-12-01_patience-unserved_probe-solo.log`, `research/traces/2026-12-01_patience-unserved.log`.
- Car and anim probes: `research/probe/2026-12-01_carwatch_probe-*.log`, `2026-12-01_animdump_probe-*.log`.
- Bytecode: `AISpawnPoint_BP_C`, `AIManager_BP_C`, `ExitPoint_BP_C`, `AIHumanBase_BP_C`, `GoToCash_C`, `TakeFuel_C`, `CashShop_BP_C`, `FuelPistol_C`, `00_MaskBack_C`, `00_Vehicle_C`.
- Headers: `GSS2.hpp` (`UAIManager`, `AAICharacterBase`, `UTaskBase`, `AInteractableActor`, `AGSSGameState`, `ACashShop`, `AGSSWheeledVehicle`, `ABackMask`, `AAISpawnPoint`, `AAIExitPoint`), `GSS2_enums.hpp` (`ETaskResult`, `ERenown_Reasons`, `EVehicleOptymalizeType`), `NopeAISystem.hpp`, BP headers `AIManager_BP.hpp`, `AIHumanBase_BP.hpp`, `AI_Human.hpp`, `GoToCash.hpp`, `00_Vehicle.hpp`, `00_MaskBAck.hpp`, `ExitPoint_BP.hpp`.
- Mod: `mod/GSSCoop/src/game/customers/`, `game/customers/replicas/`, `game/shop/checkout/`.
