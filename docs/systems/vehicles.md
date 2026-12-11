# Vehicles

> **Status:** syncing (customer cars' parked flag, lamps, alarm and hood, and a client's hood clicks made on the host; Rudy's seat, pose, bucket and the dunes it digs; see "Implemented" under the sync design). Still mapped only (open: a client-side check of delivery replicas, and a stuck car that actually teleports. Earlier steps: static: dumps and bytecode; customer car spawn and the delivery truck traced, truck spawn path traced 2026-12-02; tanker order and pour traced 2026-12-02; repair customer spawn partly traced; delivery replicas checked statically 2026-12-03; Rudy and the products truck exit traced 2026-12-03; stuck car traced but no unstuck happened).
> **Sources:** `research/traces/2026-12-03_rudy-drive-dig.log` (Rudy 1.9-61.2 s), `research/traces/2026-12-03_products-truck-arrival-exit.log` (truck 29.9-240.0 s), `research/traces/2026-12-03_stuck-car.log`, `research/traces/2026-12-01_register-checkout-params.log` (car spawns 6.649, 7.582), `research/traces/2026-12-01_pc-order-and-delivery.log` (truck 11.8-99.1 s), `research/traces/2026-12-02_products-order-truck-spawn-second-order.log` (truck spawn 50.8 s), `research/traces/2026-12-02_fuel-order-tanker-pour.log` (tanker 20.7-356 s), `research/traces/2026-12-02_workshop-restore-upgrade.log` (repair customer 35.4 s), `research/dumps/build-22000268-full` (headers, bytecode, object dump).
> **Needed by:** "Delivery truck arrival and unloading", "Fuel tank levels and tanker refills", and every card that shows a customer car (customers, fuel, car services).

## Summary

Every road vehicle is an `AGSSWheeledVehicle` (a PhysX `AWheeledVehicle`). AI vehicles (customer cars, the products truck, the fuel tanker, the parts truck, the tourist bus) all share the BP base `00_Vehicle_C`, are spawned by `UAIManager`, and are driven along a generated spline by the **driver's** behaviour tree (`BTT_Drive_C`), not by the car's own controller. The only player-driven road vehicle in the base map is **Rudy**, the digger (`Digger_BP_C`, a `APlayerVehicle`), used to clear sand dunes. `ATowy` (tow truck) and the RC car (`DesertCar_C`) are a DLC vehicle and a PC minigame.
Delivery trucks and the tanker come out of the same `TrySpawnVehicle` tick as customer cars; an order only makes them pending.
In co-op the host owns every AI vehicle: spawn, route, parking and despawn. Clients show inert replicas that follow the host's transform stream (already done for customer cars). A player-driven vehicle is the opposite: the driving player owns its transform, and the host only arbitrates who sits in it.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AGSSWheeledVehicle` (`/Script/GSS2.GSSWheeledVehicle`) | native | Base of every road vehicle. Driver, route (path points, spline), parts (`VehiclesParts`, child actors for doors, fuel cap, trunk, wheels), `ItemInventory`, unstuck logic, hood, `VehicleID` |
| `00_Vehicle_C` (`/Game/Blueprints/Vehicles/00_Vehicle`) | BP | Base of all AI vehicles. `SetupCarColors` (random paint), `VehicleStartSetup`, `StartDriving` / `StopDriving` / `ExitVehicle`, lamps, horn, alarm, `IsXxxTruck` type tests, delivery marker (`OnTimePassed`) |
| Customer cars: `NewCar_01_BP_C` .. `NewCar_08_BP_C`, `AmericanCar_BP_C`, `CabrioletCar_BP_C`, `PoliceCar_BP_C`, `FarmerPickup_BP1_C`, intro `AmericanPickup_BP1_C`, `RetroVan_BP1_C` | BP | Spawned with a customer (`customers.md`) |
| `ProductsTruck_BP_C` | BP | Products delivery truck. `SupBox` crate, rear doors `TruckDoor_L_BP_C` / `TruckDoor_R_BP_C` (`orders.md`) |
| `OilTruck_BP_C` | BP | **The fuel tanker.** `IsFuelDeliveryTruck` is true. Child actors `Pistolet` (a `FuelPistolMagazine_C` nozzle on a `SplineFuelMagazine_C` hose) and `FuelPlace`; `SpawnPouringSound` / `FadePouringSound` |
| `CarPartsTruck_BP_C`, `AmericanBUS_BP_C` | BP | Car-parts delivery truck; tourist bus (`Event_Bus_C:SpawnBus`) |
| `AAIVehicleController` / `AIVehicleController_BP_C` | native / BP | Possesses the car pawn. Holds `VehicleState` / `VehicleMoveState` and a `BehaviorTree` field; the BP only has `ReceiveBeginPlay`. Driving logic is not here |
| `UNewVehicleMovementComponent` | native | Kinematic spline mover: `MoveAlongSpline`, obstacle and car checks, `TeleportToLocation`, `TryDestroyActorOnRoadEnd`, drive state machine. Speed depends on distance to the local player |
| `WheeledVehicleMovementComponent4W` (`VehicleMovement`) | engine | PhysX movement. Used by the old AI path in `BTT_Drive_C` (throttle, steering, handbrake inputs) and by player vehicles |
| `BTT_Drive_C`, `BTT_DrivingMode_C`, `BTT_LeaveCar_C`, `BTT_DriverToNextTarget_C`, `BTT_MoveToVehicle_C`, `BTS_CheckDriverState_C`, `BTS_SearchTransport_C` | BP BT nodes | Run on the **driver's** controller (`AI_Human_C`). Enter car, drive, park, leave car, drive to next target |
| `APathfindingManager` / `PathManager_BP_C`, `APathPoint` / `PathPoint_BP_C`, `UnlimitedPoint_BP_C`, `APathStation`, `SplinelIneTraceActor_C` | native / BP | Road graph. `FindPath` picks path points; `PathManager_BP_C:FindAndGeneratePath` spawns a spline actor through them. Points are reserved (`StartReservePathPoint`) |
| `UAIManager` / `AIManager_BP_C` | native / BP | Spawner (`TrySpawnVehicle` for customers, repair cars, the products truck and the tanker; `SpawnAICharacter` never seen), vehicle pools, `SetupDeliveryCars`, `ComingVehicles` |
| `Delivery_NBM_v02_C`, `Delivery_NBM_Gasoline_C` | BP AI human | Drivers of the products truck and the tanker; both run `AI_Human_C:StartAI` |
| `AAISpawnPoint` / `AISpawnPoint_BP_C`, `AAIExitPoint` / `ExitPoint_BP_C` | native / BP | Spawn point with a random tick interval; exit trigger that destroys the car and its riders |
| `APlayerVehicle` | native | Player-driven vehicle: possession, input axes, boost, overheat, camera. Subclasses `ADigger`, `ATowy` |
| `ADigger` / `Digger_BP_C` (`/Game/Plugins/PPDesert/VehicleAdvBP/Blueprints/`) | native / BP | **Rudy**, the digger. World-placed (`Digger_BP_3` in the level-2 save). Digs `ARuins` dunes, has a fuel tank and overheat. Reset by `DiggerResetButton_BP_C` (`GSSFunctionLibrary:ResetDigger`) |
| `ATowy` | native | DLC tow truck with a magnet arm (`UMagnetArmComponent`). Not loaded in the base map. Out of scope |
| `ADesertCar` / `DesertCar_C` / `RCCarBase_BP_C` | native / BP | RC racing car for the PC racing minigame (`ComputerRacing_C`), a plain `AWheeledVehicle`. Out of scope |
| `AWaterVehicle`, `AWaterVehicleSpawner` | native | DLC boats. Out of scope |
| `UGlobalEventSubsystem` | native | `OnPlayerEnterVehicle(PlayerCharacter, PlayerVehicle)` delegate; `UEnterVehicleObjective` listens to it |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AGSSWheeledVehicle.VehicleID` (0x02C8) | `FGuid` | Saved identity (`FSavedVehicles.VehicleID`) | spawn |
| `AGSSWheeledVehicle.Driver` (0x03F8), `AIVehicleController` (0x0400) | `APawn*`, controller | Who drives it | spawn, `StartDriving`, `StopDriving` |
| `AGSSWheeledVehicle.StartPathPoint` / `EndPathPoint` (0x0420 / 0x0428), `CurrentPathPoints` (0x0430), `CurrentSpline` (0x03F0), `CurrentSplineDistance` (0x04C8) | refs, float | Route and progress | `PreStartDriving`, `FindAndGeneratePath`, every tick |
| `AGSSWheeledVehicle.VehicleMovementState` (0x0440) | `EVehicleMovementState` (Move, Block) | Blocked flag for the BT | `BTT_Drive_C` |
| `AGSSWheeledVehicle.VehicleOptymalizeType` (0x04C0) | `EVehicleOptymalizeType` (Default, Fuel, Repair, CarWash) | The car's job. Decides which parts it keeps | spawn (`GenerateTasks` out param), `VehicleStartSetup` |
| `AGSSWheeledVehicle.VehiclesParts` (0x04B0), `AVehiclePart.bIsBroken` (0x0389) | array, bool | Parts and their broken state (repair customers) | `VehiclePart:TryBroke` at spawn after `00_Vehicle_C:IsRepairQuest` (traced; the muted parent is probably `VehicleStartSetup`), repairs |
| `AGSSWheeledVehicle.ItemInventory` (0x02D8) | `UInventoryComponent*` | Truck cargo; tanker fuel (`CurrentFuelCapacity`) | `SetupDeliveryCars`, unloading, pouring |
| `AGSSWheeledVehicle.VehicleHoodState` (0x051C) | `EVehicleHoodState` | Hood open/closed (car services) | `SetVehicleHoodState`, `OnHoodInteraction` |
| `AGSSWheeledVehicle.bDistanceOptimizationEnabled` (0x0298), `bDisableTickWhenNotRendered` (0x02A4) | bool | Significance: far or unseen cars may tick less *(hypothesis)* | data |
| `00_Vehicle_C.DynamicMaterial` | MID | Paint, randomised in `SetupCarColors` | BeginPlay |
| interact mode (`GSSWheeledVehicle:VehicleInteractMode`, saved as `FSavedVehicles.InteactionMode`) | bool | Car is parked and its parts (doors, fuel cap) are interactable | park (`BTT_LeaveCar_C`), drive off |
| `UNewVehicleMovementComponent.IsNewVehicleMovementEnabled` (0x00C0) | bool | Kinematic spline mode vs PhysX inputs | data, unstuck |
| `UNewVehicleMovementComponent.DriveState` (0x01C8), `CurrentSpeed` (0x01E4), `bStoppedByObstacle` (0x01C9), `CurrentObstacleVehicle` (0x01F8) | `EDriveState`, float, bool, ref | Drive state machine (DRIVING, SLOWING_FOR_TURN, STOPPING_GOAL, STOPPING_OBSTACLE, STOPPED) | every tick |
| `UNewVehicleMovementComponent.PlayerCharacter` (0x01A8), `DriveFasterWhenFarAwayFromPlayer` (0x013C), `PlayerDistanceSpeedTresholds` (0x0140) | ref, bool, array | Cars speed up when far from **the local player** | data |
| `AAIVehicleController.VehicleState` / `VehicleMoveState` (0x0338 / 0x0339) | enums (Idle/Move/Repair; Driving/Stopped/Flying) | Controller-level state | not seen written by BP |
| `APathPoint.IsOccupied` (0x0261), `IsExhausted` (0x0260) | bool | Parking spot / path point reserved | `StartReservePathPoint` / `StopReservePathPoint` |
| `UAIManager.ComingVehicles` (0x00B0) | `TArray<TSubclassOf<AGSSWheeledVehicle>>` | Special vehicles queued or on the way. Read by `GSSGameState_BP_C:Delivery Status Old`; added to by `Event_Bus_C:SpawnBus` and the trucks' event graphs | events, truck BeginPlay *(hypothesis)* |
| `UAIManager.VehiclesToSpawn` (0x00C0), `VIPVehicles` (0x0100), `MaxVehiclesOnMap` (0x0304), `CurrentSpawnPoint` (0x0330), `RudyClassBP` (0x0220), `TowyClassBP` (0x0248) | pools, int, refs | Spawn pools and cap | data, upgrades |
| `AAISpawnPoint.MinTime` / `MaxTime` (0x0220 / 0x0224), `TimeToSpawn` (0x0258), `LastVehicleSpawned` (0x0260) | float, ref | Spawn timing per point | `SetTime`, `OnTrafficImpactUpdated` |
| `AGSSGameState.Vehicles` (0x0918), `bSpawnNewVehiclesIsBlocked` (0x0938), `AISpawnPoint` (0x03E8) | `TArray<APawn*>`, bool, array | Live vehicle list (used by delivery status, `Picklock_C`, `WareHouse_C`); a global spawn block | spawn/destroy *(hypothesis: native)* |
| `APlayerVehicle.OriginalCharacter` (0x0610) | `ACharacter*` | The walking pawn the player left; non-null means occupied *(hypothesis)* | `PossesPlayerVehicle` / `UnPossesPlayerVehicle` |
| `APlayerVehicle.ForwardAxisValue` / `InputAxisMoveRight` (0x0618 / 0x061C), `bIsBoostActive` (0x062D), `bEngineCrashed` (0x062E), `bHandbrakePressed` (0x062F), `CurrentOverheat` (0x0664) | float, bool | Driver input and engine state | driver input, tick |
| `ADigger.TargetHoldDistance` / `CurrentHoldDistance` (0x0670 / 0x0674), `OverlappedSandDune` (0x0678), `Digger_BP_C.FillMinigameActive` | float, ref, bool | Bucket position, dune under the bucket, digging minigame | driver input |
| `ARuins.Stage` (0x0238) | int32 | Sand dune size | `Ruins:SetStageLevel` from `Digger_BP_C` |
| save `FSavedRudy` (`UGSSSaveGame.SavedRudy`), `FSavedTowy` | struct | Rudy: transform, fuel, overheat, bucket, `bHasSand` | `GSSGameInstance:SaveRudy` / `LoadRudy` |
| save `FSavedAICharacters.SavedVehicles` (`FSavedVehicles`) | struct | Each AI car with its driver: class, `VehicleID`, transform, inventory, setup, path point names, repair parts, trunk lock | save/load |
| save `FGameStateSave.FuelToDelivery` / `AirportFuelToDelivery` | float | Fuel ordered, not yet poured. At tanker setup the litres move by `AddFuel` from `AGSSGameState.ProductsInventory` to the truck, so the live pending amount sits in that inventory *(how it relates to `FuelToDelivery` is open)* | `PC_FuelOrder:TryOrderFuel`, tanker setup |

## Flow

### Customer car spawn and drive (traced, `register-checkout-params.log` 6.649-8.9)

Already mapped in `customers.md`; summary for vehicles:

1. `AIManager_BP_C:TrySpawnVehicle` (S, no BP caller, so a native caller; probably the spawn point tick *(hypothesis)*) then `AIManager:TrySpawnVehicle` (N) then `GenerateRandomTasks`, `GenerateTasks`, `RandomCustomerVehicleAndCharacter`, `RandomCharacter` (N, host RNG).
2. Next frame (6.665, so an async class load *(hypothesis)*): driver pawn and `AI_Human_C:ReceivePossess`; car: `Wheel_BP_C:UserConstructionScript` x4, trunk `00_MaskBack_C:RandomAwards`, `00_Vehicle_C:ReceiveBeginPlay` then `SetupCarColors`, `SpawnMarkerPoint`.
3. Called natively after BeginPlay: `00_Vehicle_C:VehicleStartSetup` (setup type), `VehicleInteractMode` then `GSSWheeledVehicle:VehicleInteractMode`, `EnableLamps`, then `AIVehicleController_BP_C:ReceiveBeginPlay` (the car pawn gets its own controller).
4. `AI_Human_C:StartAI` then `CharacterController:InitiativeTask` then `GoToHome_C:InitializeTask` / `StartTask`. Then `BTS_SearchTransport_C`, `BTS_CheckDriverState_C`, `BTT_MoveToVehicle_C` (walk to car, entry montage, `ANS_CarEnterWarp_C`).
5. (7.966) `GSSWheeledVehicle:PreStartDriving` then `StartDriving` then `NewVehicleMovementComponent:TryStartDriving`; `BTT_Drive_C:ReceiveExecuteAI` then `PathfindingManager:FindPath` (via `PathManager_BP_C:FindAndGeneratePath`, which spawns a `SplinelIneTraceActor_C` and fills its spline); `BTT_DrivingMode_C:ReceiveExecuteAI`.
6. Driving (`BTT_Drive_C:ReceiveTickAI`, muted): in new mode it calls `NewVehicleMovementComponent:MoveAlongSpline`; in old mode it computes control points on the spline (`CalcControlPoints`, `CalcDirection`) and feeds `SetThrottleInput` / `SetSteeringInput` / `SetHandbrakeInput`. Box traces stop it for obstacles; `GSSWheeledVehicle:TryProgressUnstuck` / `ResetUnstuckProgress` handle stuck cars; `FindOtherParkingSpotBecauseThisIsBlockedByCarWithoutDriver` re-routes.
7. Arrive: `BTT_LeaveCar_C:ReceiveExecuteAI` then `00_Vehicle_C:StopDriving` then `GSSWheeledVehicle:StopDriving`, `00_Vehicle_C:StopVehicle` then `NewVehicleMovementComponent:TryStopDriving`, `00_Vehicle_C:ExitVehicle` (`pc-order-and-delivery.log` 81.436).
8. Leave: `BTT_DriverToNextTarget_C:ReceiveExecuteAI` then `GSSWheeledVehicle:PreStartDriving`, `PathPoint:StartReservePathPoint`, and the drive steps again.
9. Despawn: the car drives into `ExitPoint_BP_C`. Its overlap event broadcasts `OnVehicleFinishTrace`, calls `DestroySelf` on attached actors (the riders) and `K2_DestroyActor` on the car and its parts. `NewVehicleMovementComponent:TryDestroyActorOnRoadEnd` is a second path (never seen in a trace).

### Products truck (traced, `pc-order-and-delivery.log`, spawn from `2026-12-02_products-order-truck-spawn-second-order.log`)

Details in `orders.md`. Vehicle side:

1. The order only makes the delivery pending. The truck comes from the ordinary spawn tick: (2026-12-02, 50.811, 2.1 s after the order) `AIManager_BP_C:TrySpawnVehicle`, `AIManager:TrySpawnVehicle` (N), which calls `00_Vehicle_C:IsTouristBus` twice on `Default__ProductsTruck_BP_C`. `AIManager:SpawnAICharacter`, `SpawnAICharacterSynchronously` and `GetCharacterRequiredByVehicle` never appear; the spawn is native inside `TrySpawnVehicle`. In the older trace this tick was muted, which made the spawn look parentless.
2. (11.839; 50.861 in the 2026-12-02 trace, driver `Delivery_NBM_v02_C`) `ProductsTruck_BP_C:ReceiveBeginPlay`, `VehicleInteractMode`, then `AIManager_BP_C:SetupDeliveryCars` then `AIManager:SetupDeliveryCars(Character, Vehicle)` (N). The BP override branches on `IsProductsDeliveryTruck`, `IsFuelDeliveryTruck`, `IsPartsDeliveryTruck`, `IsGarbageTruck`, `IsTouristBus`, `IsRVCamper`, ... and calls `LoadInventoryTruck` (products) or `InventoryComponent:AddFuel` on the truck inventory (tanker). Then `AI_Human_C:StartAI` for the driver (so delivery drivers do pass the customer spawn hook) and `GoToMagazine_C:InitializeTask` / `StartTask`. `VehicleStartSetup` is absent from all 2026-12-02 gameplay traces, customer cars included, so it was muted there.
3. (12.839) `00_Vehicle_C:OnTimePassed` then `GSSFunctionLibrary:CreateObjectiveMarker` (truck marker).
4. (13.106) Driver seated (`VehicleEnteringFinished`), `VehicleInteractMode` off: the truck drives in (driving calls muted in this older trace).
5. (94.821) `BTT_LeaveCar_C:ReceiveExecuteAI` then `ProductsTruck_BP_C:VehicleInteractMode` only. No `StopDriving` / `ExitVehicle`: **the delivery driver stays in the cab**. `GSSWheeledVehicle:StopDrivingNoExit` was under `[Params]` on 2026-12-03 and never fired, so the parking stop goes another way (native, or `BTT_LeaveCar_C` alone).
6. (99.122) After unloading: `SetTruckDoorsOpen`, then `BTT_DriverToNextTarget_C` and the truck drives off.
7. 2026-12-03 trace: spawn 29.898 (`SetupDeliveryCars`, driver `Delivery_NBM_v03_C`), a reposition `GSSWheeledVehicle:PreStartDriving` at 117.058, unload done at 120.409 (`GoToMagazine_C:FinishBeginTask(TaskSuccess)`, `GoToMagazine_C:CloseVehicleDoors`, `SetTruckDoorsOpen(bOpen=False)`, `GoToHome_C:StartTask`), then (120.425) `BTT_DriverToNextTarget_C:ReceiveExecuteAI` and `PreStartDriving` to an `UnlimitedPoint_BP_C`.
8. (240.010) The truck reaches an exit 120 s later: `ExitPoint_BP_C:BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature`, `GoToHome_C:FinishBeginTask(TaskIgnore)`, `AIHumanBase_BP_C:ReceiveDestroyed` on the driver, `ProductsTruck_BP_C:ReceiveDestroyed`, `ObjectiveMarker:DestroyMarker` (the truck marker). Nothing else traced under the truck's `ReceiveDestroyed`, so a fully unloaded truck gives nothing back; the `ComingVehicles` branch is probably only for trucks destroyed with cargo left *(hypothesis)*. An earlier truck died the same way at 12.779.

### Fuel tanker (traced, `2026-12-02_fuel-order-tanker-pour.log`)

Tank levels and the fuel price are in `fuel.md`; this is the vehicle side. 100 L ordered for $225, with the station tank at 60.3 of 200 L.

1. (20.721) `PC_FuelOrder:TryOrderFuel` (N), then `GSSGameState_BP_C:DeliveryStatus`, money widgets, `QuestChallengeManager:StatUpdated`. No vehicle yet. Fuel and products deliveries have separate status lines on the PC (the fuel line said "waiting for an order" while a products truck was out), so they don't block each other.
2. (28.780, 8 s later) The same spawn tick as the products truck: `AIManager_BP_C:TrySpawnVehicle`, `AIManager:TrySpawnVehicle` (N), `00_Vehicle_C:IsTouristBus` twice on `Default__OilTruck_BP_C`.
3. (28.813) `SplineFuelMagazine_C:UserConstructionScript` (hose), `OilTruck_BP_C:ReceiveBeginPlay` (`IsFuelDeliveryTruck`, `FuelPistolMagazine_C:UsePistol` / `EnablePistolLine` on the nozzle), then `AIManager_BP_C:SetupDeliveryCars` with driver `Delivery_NBM_Gasoline_C`, fuel branch: **`InventoryComponent:AddFuel(100)` on the truck's `ItemInventory` and `AddFuel(-100)` on `ProductsInventory`** (the game state's pending stock). Then `AI_Human_C:StartAI`, `GoToFuelMagazine_C:InitializeTask` / `StartTask`. (29.815) `CreateObjectiveMarker` (truck marker).
4. (105.063) Parked: `BTT_LeaveCar_C:ReceiveExecuteAI`, `00_Vehicle_C:StopDriving`, `StopVehicle`, `ExitVehicle`. **Unlike the products driver, the tanker driver gets out** and walks to the fuel magazine (`BTT_MoveTo_C`).
5. (119.884) `BTT_DoActionTask_C`, `GoToFuelMagazine_C:StartTask` again: `GSSGameState:CheckIfFeatureOwned` (probably the automatic valve, not owned here), `FuelPistolMagazine_C:UsePistol` (nozzle into the magazine), `CreateObjectiveMarker` (the "fuel delivery" marker at the magazine), then `OilTruck_BP_C:FadePouringSound` every frame while it waits.
6. (324.824) The player LMBs the valve: `PlayerCharacter_BP_C:ForceTraceLine`, **`FuelWheel_C:SimpleInteraction`** (S), `CheckIfFeatureOwned`, `AICharacterBase:GetAICharacterState`, `FuelWheel_C:StartAnimation` (3 s `Timeline_0`). The truck waited 205 s for this.
7. (327.806) `FuelWheel_C:Timeline_0__FinishedFunc`, then every frame a pair of `InventoryComponent:AddFuel`: -0.166667 on the truck's `ItemInventory`, +0.166667 on the station's (the player state's) `ItemInventory`, and `OilTruck_BP_C:SpawnPouringSound`. That is 10 L/s at 60 fps, 100 L in 10 s. The rate per frame means pour speed depends on frame rate *(hypothesis)*. The tank read 160.3 L afterwards, so nothing was lost.
8. (337.807) `GoToFuelMagazine_C:FinishBeginTask(TaskSuccess)`, driver dialogue, `UsePistol` / `EnablePistolLine` (nozzle back), magazine marker destroyed. (340.990) `GoToFuelMagazine_C:CustomEvent_0`, `TaskBase:FinishEndTask`, `GoToHome_C:InitializeTask` / `StartTask`.
9. (349.724) `BTT_MoveToVehicle_C` succeeds, (355.240) driver seated. The trace ends at 356 s before the tanker reaches an exit.

Static only: `OilTruck_BP_C`'s event graph reads `AIManager.ComingVehicles` and `ItemInventory.CurrentFuelCapacity` and cleans up on `ReceiveDestroyed`; `GoToFuelMagazine_C` stops at `MaxFuelCapacity` *(not exercised: the tank had room)*.

### Delivery vehicles on clients today (static, 2026-12-03)

Read from the mod code and the truck bytecode; never seen in a session log.

1. **They already go out as customer cars.** `Delivery_NBM_v02_C` and `Delivery_NBM_Gasoline_C` are `AI_Human_C` and run `StartAI`, and `CustomerShare` tracks every non-employee `AI_Human_C` after `StartAI`. So the host already sends the products truck and the tanker in a `CustomerSpawn` with `vehicle_class` `ProductsTruck_BP_C` / `OilTruck_BP_C`, and clients spawn an inert replica of the right class (`CarReplicas`: setup type before BeginPlay, `make_inert`, paint).
2. **Replicas get no cargo.** `AIManager:SetupDeliveryCars` is only called from `AIManager_BP_C` on the native spawn path, so a replica truck has an empty `ItemInventory` and runs no `AddFuel`. That is right: unloading and pouring are host-side (`orders.md`, `fuel.md`).
3. **Replicas still run their event graphs.** BeginPlay, `ReceiveTick` and `00_Vehicle_C:OnTimePassed` run, so a client gets the truck's objective marker, which is wanted. Both truck graphs also `Array_Add` to `AIManager.ComingVehicles` and touch `GSSGameState.ProductsInventory`, and both have `ReceiveDestroyed`. Reading `CurrentFuelCapacity` next to `AddFuel` on `ProductsInventory` looks like "give back what wasn't delivered" when a truck is destroyed early *(hypothesis)*. On a replica the inventory is empty, so the give-back is zero, but a re-added `ComingVehicles` entry could leave the client's delivery status saying a truck is coming *(hypothesis; check on a client after a delivery)*. The mod now removes any such entry on a client and keeps exactly one while the host's vehicle is coming (`orders.md`, "The PC delivery status on a client").
4. **Client start removes local delivery drivers.** `remove_local_customers` on a client destroys every non-employee `AI_Human_C` and its car, delivery drivers included. That is correct while the host owns deliveries, and the client's spawn tick is blocked anyway.
5. **Driver stays in the cab.** `GSSWheeledVehicle:StopDrivingNoExit` is referenced from `00_Vehicle_C` and `BTT_LeaveCar_C`, which fits the products driver staying seated (step 5 above). Walker replicas follow the host's `Vehicle` flag, so the seated pose should carry over.
6. **The tanker's hose and pour sound** come from the driver's `GoToFuelMagazine_C`, which replicas don't run. `TankerHose` (`fuel.md`) sends the host's `FuelPistolMagazine_C:UsePistol` target and `SpawnPouringSound` arguments keyed by the car's id, and clients repeat the calls on the replica.
7. `AGSSGameState.bSpawnNewVehiclesIsBlocked` has no Blueprint reader or writer. If native code honours it, it would be a simpler client spawn switch than blocking `TrySpawnVehicle`; untested.

### Repair customer spawn (partly traced, `2026-12-02_workshop-restore-upgrade.log` 35.444)

1. (35.444) `AIManager_BP_C:TrySpawnVehicle`, `AIManager:TrySpawnVehicle` (N), as for any customer.
2. (35.461) `AmericanCar_BP_C:ReceiveBeginPlay`, then under a muted parent (probably `VehicleStartSetup`): `00_Vehicle_C:IsRepairQuest`, **`VehiclePart:TryBroke`** (N) on three parts (a wheel, the left mirror, the right door), each followed by its `UpdateVehiclePart`. Then `UpdateVehiclePart` on every part (doors, wheels, coolant, oil, battery, washer fluid, mirrors).
3. `AI_Human_C:StartAI`, `GoToCarRepair_C:InitializeTask` / `StartTask`, `IteractableActorTask:FindAndAddAsCustomer`.

Which parts really broke (`bIsBroken`) isn't in the trace; the repair minigame itself belongs to car services (no doc yet).

### Rudy, the player's digger (traced, `2026-12-03_rudy-drive-dig.log`)

Rudy has the same path on every machine: `/Game/Maps/Sublevels/Logic/Logic_Main.Logic_Main:PersistentLevel.Digger_BP_3`. The dunes are world-placed too (for example `/Game/Maps/Demo_map_Environment.Demo_map_Environment:PersistentLevel.Ruins_10`, plus `Ruins_` actors in `DemoMapka` and `Junkyard`; the one dug here was `Ruins_17`, class `Ruins_7_C`), so both can be named by path.

1. **Idle:** Rudy is possessed by its own `AIVehicleController_BP_C` in `Logic_Main` when nobody drives it.
2. **Enter** (1.918): `PlayerCharacter_BP_C:InpActEvt_Interaction_F_K2Node_InputActionEvent_17(Key=F)` (S, blockable), `ActionManagerSubsystem:IsGameplayStuffUnlocked`, then `PlayerVehicle:PossesPlayerVehicle()` (N) on `Digger_BP_3`. Inside it: the digger HUD (`WBP_Digger_New_C`, `MiniGames_Tutorial_C`), `PlayerCharacter_BP_C:K2_OnEndViewTarget` (the walking pawn stays in the world; only the view moves), `Digger_BP_C:ReceiveUnpossessed` from the AI controller, `Digger_BP_C:ReceivePossessed` by `GSSPlayerController_BP_C`, an achievement. The ubergraph is the only caller of `PossesPlayerVehicle`, and it's a native straight from bytecode, so the interact event is the place to block.
3. **Driving:** `PlayerVehicle` input functions feed PhysX; `Digger_BP_C:OverheatHandling` and `PlayerVehicle:GetCurrentOverheat` run each frame.
4. **Fill** (30.223): under a muted parent (a montage notify *(hypothesis)*), `Digger_BP_C:Full`, `Digger:SetIsFull`, `Digger_BP_C:ShowSand`, `Ruins:GetStageLevel`, **`Ruins:SetStageLevel(NewStage=2)`** on `Ruins_17`, then `Ruins_7_C:UpdateRuins` and its timeline (the dune shrinks over time).
5. **Empty** (46.917): `Digger_BP_C:OnCompleted_228231E340467873746E75AB1505AE68` (montage end), `Digger_BP_C:Empty`, `Digger:SetIsFull`, `ShowSand`. `PlayerVehicle:InputActionPrimary` follows (47.319).
6. **Exit** (49.052): `Digger_BP_C:InputActionInteraction` (S, blockable), `PlayerVehicle:InputActionInteraction` (N), `PlayerVehicle:UnPossesPlayerVehicle` (N): `ReceiveUnpossessed`, `GSSPlayerController:FlushPressedKeys`, `Digger_BP_C:StopEngine`, `PlayerCharacter_BP_C:K2_OnBecomeViewTarget`, HUD widgets destroyed, then `ReceivePossessed` by the AI controller again. (49.151) `Digger_BP_C:CoolEngineOnUnposses`.
7. **Reset** (61.229): LMB, `PlayerCharacter_BP_C:ForceTraceLine`, `DiggerResetButton_BP_C:SimpleInteraction` (S, blockable), `Digger_BP_C:Empty`, `GSSFunctionLibrary:ResetDigger(bTriggerAchievement=True)`.

The host log of the same session shows a client clicking Rudy's fuel cap: the fuel code treats `Digger_BP_3` as a car whose owner is the AI controller, and the click returns false. Refuelling Rudy with a can is still unmapped.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `AI_Human_C:StartAI` | post (host) | Existing customer and car spawn detection (`CustomerShare`). Delivery drivers (`Delivery_NBM_v02_C`, `Delivery_NBM_Gasoline_C`) pass here too, right after `SetupDeliveryCars`, and are already sent as customers with their truck |
| `AIManager:SetupDeliveryCars` | post (host) | Not needed for spawning (see above). Only useful if clients ever need the cargo, which they don't |
| `ProductsTruck_BP_C:ReceiveDestroyed`, `OilTruck_BP_C:ReceiveDestroyed` | skip (client), if the `ComingVehicles` hypothesis holds | Stop a replica's destroy from re-queuing a delivery in the client's game state |
| `00_Vehicle_C:SetupCarColors` | post (host) | Read paint (done, `CarPaint`) |
| `00_Vehicle_C:VehicleStartSetup`, `VehiclePart:TryBroke` | post (host) | Setup type and which parts broke; needed by car services |
| `00_Vehicle_C:VehicleInteractMode` | post (host) | Parked flag. Clients need it so the replica's doors and fuel cap become interactable |
| `GSSWheeledVehicle:PreStartDriving` / `StartDriving` / `StopDriving` / `StopDrivingNoExit` | post (host) | Optional drive events (lamps, engine sound on replicas) |
| `NewVehicleMovementComponent:TeleportToLocation` | post (host) | Mark the next pose as a snap so clients don't smear the jump |
| `ExitPoint_BP_C:BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature` | skip (client) | **The client's own game destroys replica cars that reach an exit.** Skip it on clients, or turn off the replica's overlaps (`00_Vehicle_C:EnableOverlaps(false)`) |
| `NewVehicleMovementComponent:TryDestroyActorOnRoadEnd` | skip (client) | Second local despawn path |
| `ProductsTruck_BP_C:SetTruckDoorsOpen`, `TruckDoor_L_BP_C:SimpleInteraction` | post | Truck doors (`orders.md` `TruckDoor`) |
| `GoToFuelMagazine_C:StartTask` (second call, from `BTT_DoActionTask_C`) / `FinishBeginTask` | post (host) | Tanker at the magazine waiting for the valve; pour done. The tank level itself goes through `fuel.md` |
| `FuelWheel_C:Timeline_0__FinishedFunc` | post (host) | Pour start. The per-frame `AddFuel` pairs and `SpawnPouringSound` / `FadePouringSound` are too hot to hook; send start and end only |
| `FuelWheel_C:SimpleInteraction` (S) | pre (client) | Valve open. Needed in this save; probably skipped when an automatic-valve feature is owned (`CheckIfFeatureOwned`) *(hypothesis)*. A client's click goes to the host, which runs it on its own wheel |
| `PlayerCharacter_BP_C:InpActEvt_Interaction_F_K2Node_InputActionEvent_17` | pre (every machine) | **Seat lock.** `PlayerVehicle:PossesPlayerVehicle` is native and called straight from the player's ubergraph, so block the interact event instead, and only when the player's interact target is a `APlayerVehicle` someone else holds (or not yet granted). Ask the host; when granted, call `PossesPlayerVehicle` on the digger ourselves. Fallback if the target can't be read: post-hook `Digger_BP_C:ReceivePossessed` and give the pawn back at once when denied |
| `PlayerVehicle:PossesPlayerVehicle` | post | Seat taken: start streaming the driver's transform |
| `Digger_BP_C:InputActionInteraction` (S) | pre or post | Leaving Rudy. Post: release the seat on the host |
| `PlayerVehicle:UnPossesPlayerVehicle`, `Digger_BP_C:ReceiveUnpossessed` | post | Release the seat; stop streaming |
| `Digger_BP_C:Full`, `Digger_BP_C:Empty` (S) | post (driver) | Bucket state for other players' replica |
| `Ruins:SetStageLevel`, `Ruins:AddRemoveRuinLevel` | pre (client) / post (host) | Dune changes are world state: the client asks, the host applies and broadcasts |
| `DiggerResetButton_BP_C:SimpleInteraction` (S) | pre (client) | Reset button. `GSSFunctionLibrary:ResetDigger` is a native called from it, so block the button and route it to the host |
| `AIManager_BP_C:TrySpawnVehicle` and the other spawn entries | skip (client) | Existing (`ClientAuthority`). The same tick spawns the products truck and the tanker, so a client's own orders probably get no vehicle today *(hypothesis, `orders.md`)* |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| When and what AI vehicle spawns, its class, paint, setup, broken parts | host (all RNG) | Spawn an inert replica from the host's message |
| AI route, speed, parking spot, stuck handling, teleports | host | Follow `AiTransforms`; no BT, no physics, no `NewVehicleMovementComponent` |
| AI vehicle despawn | host | Skip local exit and road-end destroys; remove on `CustomerGone` |
| Delivery truck cargo, doors, unloading | host (`orders.md`) | Apply results |
| Tanker pouring and the station tank | host; any player may open the valve, run on the host | Show the hose and sound; apply the tank level (`fuel.md`) |
| A client's own order truck or tanker | **host**: its own spawn tick sends the vehicle once the order is pending on the host (`orders.md`; the host-side probe is still to do) | Replica only. Today a client's order probably gets no vehicle at all, since `ClientAuthority` blocks the spawn tick |
| Who sits in Rudy | host (first request wins) | Wait for the grant, else "in use" |
| Rudy's motion, bucket, engine state | **the driving player** | Others show a kinematic replica from the driver's stream |
| Dune stages, Rudy's fuel and save fields | host | Apply broadcasts |

## Sync design (draft)

The customer car path (`CustomerSpawn` with a car, `AiTransforms`, `CustomerGone`) already covers spawn, motion and removal of any AI vehicle that has a driver, delivery trucks and the tanker included. No separate VehicleSpawn is needed: the client can tell the kind from `vehicle_class`. New messages, in order of need:

| Message | Dir | Channel | Fields |
|---|---|---|---|
| VehicleState (shipped, 88) | host to all | reliable | `u32 vehicle`, `u8 flags` (parked, lamps, alarm, hood open). See "Implemented" below. Truck doors stay in `DeliveryTruck`; broken parts belong to car services |
| AiTransforms (existing) | host to all | unreliable | add a snap bit for teleports |
| TankerHose (shipped, 67) | host to all | reliable | The hose and pour sound only (`fuel.md`). The tank level already comes through `TankLevel`; a state for "waiting for the valve" isn't sent |
| Seat | client to host / host to all | reliable | Shipped as a station lock (`LockClaim`, `LockState`), see below |
| VehiclePose (shipped, 136) | driver to host, relayed | unreliable while moving, reliable last | Pose, arm, axes, fuel, overheat, sand. See below |
| DuneStage (shipped, 137) | any to host, host to the others | reliable | `u32 dune` (an entity), `i32 stage` |

Identity: spawned vehicles use mod net ids; world-placed ones (Rudy, `Digger_BP_3`; the dunes, `Ruins_<n>`) use their actor path, which is the same on every machine. `AGSSWheeledVehicle.VehicleID` could map saved cars across save/load and join *(hypothesis)*.

### Implemented: parked, lamps, alarm and hood of customer cars (protocol 32, `game/customers/VehicleStateShare`, `core/sync/VehicleStates`)

Off with `ShareCustomers=off`. The wire format is in `docs/protocol.md` (`VehicleState`, 88).

- **Why its own message:** interact mode is not a reflected field (only `GetVehicleInteractMode` and the saved `FSavedVehicles.InteactionMode`), the alarm has no field at all, and customer cars are not in `EntityRegistry` (they only take an id from `allocate_id`), so the field mirror can't address them.
- **Host:** twice a second, and at once after a hooked call, every car in `CustomerShare::host_cars()` except `ProductsTruck_BP_C` (`DeliveryShare`) and `OilTruck_BP_C` (`TankerHose`) is read: parked from a post-hook on `00_Vehicle_C:VehicleInteractMode` (`bEnable`), else `GetVehicleInteractMode`; lamps from `00_Vehicle_C.LightEnabled`; alarm from a post-hook on `00_Vehicle_C:VehicleAlarm` (`bEnabled`); hood from `VehicleHoodState`, with `OPEN` and `OPENING` counted as open. A change is broadcast; a joiner gets every car after `CustomerShare` has sent the cars. Cars that are gone are forgotten.
- **Client:** flags wait until the car's replica exists, and a respawned replica gets them all again. Parked runs `VehicleInteractMode` and then `make_car_inert` again (`park_replica` in `game/customers/CarControls`, also used by the products truck replica and `FuelClient::prepare_car`), so the doors, fuel cap and hood become usable as on the host. Lamps run `EnableLamps` when `LightEnabled` differs, checked after interact mode since that call sets the lamps too. The alarm runs `VehicleAlarm`. The hood runs `SetVehicleHoodState(OPENING / CLOSING)` on a change and `SetVehicleHoodState` plus `SnapHoodToLocation(OPEN / CLOSED)` on a new replica.
- **Not checked in game yet:** that `SetVehicleHoodState(OPENING)` animates the hood without `OnHoodInteraction`, and that the alarm ends with a `VehicleAlarm(false)` call (if it stops on its own timer, the host keeps sending it as on until the next call).

### Implemented: a client's hood click on a replica (action 105, `VehicleStateShare`, `core/sync/VehicleStates`)

- **The game's click (static, build 22000268):** the hood is the child actor of `AGSSWheeledVehicle.MaskFront`, a `00_Mask_C` (`Mask_AmericanCar_C` and `Mask_Cabriolet_C` add nothing). `00_Mask_C:SimpleInteraction(Pawn, UPrimitiveComponent)` casts its parent actor to `GSSWheeledVehicle` and calls `OnHoodInteraction`. `InteractMode` turns the hood's collision on and off, so it is clickable only while the car is in interact mode. In play that means a repair car on the garage lift (tested 2026-12-10); a car parked at a pump never had a clickable hood. Native `OnHoodInteraction` (exe `0x14157a1d0`): `CLOSED` or `CLOSING` becomes `OPENING`, `OPEN` or `OPENING` becomes `CLOSING`, then it plays `HoodOpeningSound` attached to the car. Native `SetVehicleHoodState` (`0x14157d950`) sets the state and plays `HoodClosedSound`, `HoodOpeningSound` (for both moving states) or `HoodOpenedSound`, so a replica set by `VehicleState` makes the same sound. The animation itself runs on tick (`AnimateVehicleHoodIfNeeded`). The other callers of `OnHoodInteraction` are `CarLift_BP_C:Close Vehicle Hood` and `Employee_Garage_C`; neither is a player click.
- **Client:** `00_Mask_C:SimpleInteraction` is blocked on the hood of a replica that `VehicleState` covers (found through `MaskFront`) while the client shows the host's customers. The wanted state is the opposite of the replica's hood. The ask goes out on the next tick as action 105 (entity = the car's id, args `u8 open`), and further clicks on that car are swallowed until the answer. A refused or timed-out ask logs one line and changes nothing.
- **Host:** the car must be one `VehicleState` covers and must be parked (the same read as the parked flag). If its hood is already that way, the ask is accepted with no call. Otherwise the host runs `OnHoodInteraction` on its car, so the sound and animation play there, and polls at once, so `VehicleState` takes the new hood to every client, the asker included. Applying `VehicleState` calls `SetVehicleHoodState` directly and never goes through `SimpleInteraction`, so it is never sent back as a click. The host's own clicks are not touched.
- **The trunk has no open state to send.** `00_MaskBack_C` (`ABackMask`) has no lid animation and no state like the hood's: clicking it runs the lock check, the lockpick minigame and `OpenMask`, which is the loot. A successful open already goes through the host (action 80, `TrunkShare`). A failed pick (`OpenMask(false)`) still runs only on the client. There it shows `WBP_LootingFailed`, takes the trunk money, sets the replica's alarm, calls `GoToHome(Stealing)` if the car's owner is a customer, and zeroes the lock. The host's customer neither leaves nor sounds the alarm. This needs its own trace (see the trunk lockpicking trace in `customers.md`).
- **Not checked in game yet:** that the blocked `SimpleInteraction` leaves the client's interaction prompt in a good state, and that the clicking player hears the hood. The sound plays from the replica's `SetVehicleHoodState` once `VehicleState` arrives, about one round trip later.

### Implemented: a parked car snapped into a lift or wash bay (`core/sync/SettleBlend`, `CarReplicas`, no wire change)

First two-player test of the garage (2026-12-10): on the client a repair car pulled up to the lift, then jumped a little into its final spot after the customer got out; the same at the car wash.

- **Cause, from the game's code:** both stations put a parked car in place with a snap, not a move. `CarLift_BP_C:PutInCar` (from `GoToCarRepair_C` after the customer leaves the car) calls `K2_AttachToComponent(Arrow, SnapToTarget, SnapToTarget, SnapToTarget, weld)` on the car (read from the asset's bytecode). The native `ACarWashStation::PutInCar` turns the car's physics off and attaches it to `WashedCarPosition` with `SnapToTargetNotIncludingScale` (exe, build 22000268). So the host's car jumps in one frame by however far it stopped from the spot.
- **Why it showed as a jump on the client too:** while a car stands still the host only sends a keepalive once a second. The snapped pose arrives when the client's render time (100 ms behind) is already most of the way from that keepalive to it, so the interpolator covers the jump in one step and finishes it within 0.1 s.
- **Car wash, twice:** the client also runs the station's `PutInCar` on the replica (for the hand wash setup), which snaps the replica to the bay's spot here before the host's snap has arrived through the interpolator.
- **Client, `SettleBlend`:** once the interpolated pose has held still for 0.25 s, the first change whose newest host pose is 3 cm to 4 m (or 2 degrees) away is eased in from the shown pose over 0.5 s (smoothstep). Small first steps, such as driving off, pass straight through, and so does a jump over 4 m (a real teleport).
- **Client, game moves:** every frame a replica car that is more than 2 cm from where the mod last placed it is put back at once. The wash calls this right after its `PutInCar`, so that snap is never drawn.
- **Logs** (`[GSSCoop/customers]`, once per car): `car N jumped D cm on the host after standing still; eased in here` and `car N was moved D cm by the game here; put it back on the host's pose`.
- **Not checked in game yet:** whether the host's own snap is visible (it is the same distance; it may be small enough to miss), and that nothing on the client keeps moving a parked replica every frame.

### Implemented: Rudy (protocol 35, `game/vehicles/`, `StationLocks`, `core/sync/DriveOwner`)

Off with `ShareVehicles=off` (the seat lock follows `OnePlayerPerStation`). Wire formats in `docs/protocol.md`.

- **Identity:** `PlayerVehicle` is in `k_shared_actor_classes`, so `Digger_BP_3` is an entity by path. `DuneShare` tracks `Ruins` on the host: world-placed dunes match by path, a storm's dunes by class and position at their spawner (*hypothesis*: that they spawn exactly there; a dune that doesn't match is logged and its stage waits).
- **Seat:** `StationLocks` treats a `PlayerVehicle` as a station that is in use while a `PlayerController` possesses it (other players never possess this machine's copy). The player's `InpActEvt_Interaction_F_K2Node_InputActionEvent_17` is blocked when `DisplayedActor` or the controller's `PlayerOverlapActor` is a vehicle someone else holds (*hypothesis*: which of the two the bytecode uses is unknown, so both are checked). A player who gets in anyway, or loses a race, is put out with `UnPossesPlayerVehicle` once the lock answers (`give_up`).
- **Driver:** reads the vehicle 20 times a second and sends `VehiclePose` (unreliable) when the pose moved, the arm moved 1 cm or the sand changed, and once a second regardless. After getting out it keeps sending until the vehicle has stood still for 0.75 s (at most 20 s), then sends a reliable last pose. Fuel, overheat and the sand come from `ItemInventory.CurrentFuelCapacity`, `CurrentOverheat` and `GetIsFull`.
- **Others:** the first pose turns the vehicle's physics off and deactivates its `VehicleMovement` (as for replica cars), and the host relays. Each frame the vehicle is put at the interpolated pose (100 ms behind). Each pose writes `CurrentHoldDistance`, `TargetHoldDistance`, `ForwardAxisValue` and `InputAxisMoveRight` (what `Digger_AnimBP_C` reads), fuel, `SetCurrentOverheat`, and `SetIsFull` plus `ShowSand` when the sand differs. The last pose places it exactly; it stays held still until the local player gets in, which turns physics and movement back on. A driver who leaves or goes quiet for 4 s leaves it at the last pose. A late pose from a player who isn't the seat's holder is dropped.
- **Reset button:** `DiggerResetButton_BP_C:SimpleInteraction` is blocked while another player holds the seat or Rudy is still rolling from someone else's drive. Otherwise it runs, and the presser streams Rudy from where `ResetDigger` put it until it rests.
- **Walking pawn:** the game leaves the driver's character where they got in. `LocalPlayer::character` reads `OriginalCharacter` while the pawn is a `PlayerVehicle`, so the driver's `PlayerTransform` keeps that character, not the digger.
- **Driver in the seat:** `Digger_BP_C` has its own driver body (`SkeletalMesh`, the master pose of `UpperBody`, `LowerLeg`, `Hair` and the other parts, animated by `NPC_Digger_AnimBp_C` from the input axes); its ubergraph only toggles its visibility on the driving machine, it never copies the player's look. On the other machines `VehicleShare` asks `PuppetManager` to seat the seat lock's holder (or, without locks, the player whose poses move it). `game/players/PuppetSeat` attaches the puppet to that mesh, stops its `CharacterMovement`, hides it (`SetActorHiddenInGame`) and shows each hidden part of the digger's driver body (`SkeletalMesh` and the nine parts, `SetVisibility`); the axes in `VehiclePose` drive its animation. The puppet's name tag goes above the driver body's head bone (`head`, `Head_M` or `neck_01`, through `GetSocketLocation`). When the lock is released the parts it showed are hidden again and the puppet is detached, shown, and goes back to the player's transform. (A first version sat the puppet itself in the customer car pose; it didn't fit the cab.)
- **Dunes:** a post hook on `/Script/GSS2.Ruins:SetStageLevel` (native, called from `Digger_BP_C`'s bytecode; post hooks fire either way) sends the dug stage. The host runs `SetStageLevel` on its dune and sends it on; the host's and clients' own replays are not sent again. A joining player gets every dune's `Stage`, since a save keeps only which dunes are gone *(hypothesis)*.
- **Logs** (`[GSSCoop/vehicles]`, and `[GSSCoop/game]` for the seat: `player N is driving; the vehicle shows its own driver`, `player N got out; their character stands again`): `player N is driving Digger_BP_3`, `... follows the other player's game now (physics off here)`, `... stopped; sent where it stands`, `dune N dug to stage S here`, `player N dug dune N to stage S`. Locks: `player N won Digger_BP_3 while this player was already using it; got out`.
- **Not done:** wheel spin and steering on other machines (`WheelHandler` reads the movement component, which is off there), the exhaust, boost and overheat glow, Rudy's refuelling with a can, and the Towy DLC vehicle beyond the shared seat and pose.
- **Not checked in game yet:** all of it. In particular: that F on a held Rudy is blocked by the target read (otherwise the get-in-then-out fallback shows), that physics comes back cleanly when a player gets into a held Rudy, that `SetStageLevel` on another machine shrinks or removes the dune the same way, and that a storm dune matches as an entity. For the seat: that the driver body shows and animates on a machine that doesn't drive it.

## Open questions / next traces

- [x] **Trace:** products delivery with the current tracer Keep list (`2026-12-02_products-order-truck-spawn-second-order.log`). The spawner is `AIManager:TrySpawnVehicle` on the normal tick, and `AI_Human_C:StartAI` runs for the driver. The trace ended before arrival; the drive calls (`PreStartDriving`, `BTT_Drive_C`, `StopDrivingNoExit`) stayed muted.
- [x] **Trace:** products truck arrival and exit (2026-12-03, steps 7 and 8 above). The driver stays seated, `StopDrivingNoExit` never fires, a fully unloaded truck's `ReceiveDestroyed` only removes its marker. Was asked as (`YYYY-MM-DD_products-truck-arrival-exit.log`). Order a few products, wait for the truck, unload it, then follow it until it disappears. `[Params]`: `GSSWheeledVehicle:StopDrivingNoExit`, `GSSWheeledVehicle:PreStartDriving`, `ProductsTruck_BP_C:SetTruckDoorsOpen`, `ProductsTruck_BP_C:ReceiveDestroyed`, `ExitPoint_BP_C:BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature`. Settles the driver staying in the cab and what `ReceiveDestroyed` does with `ComingVehicles`.
- [x] **Trace:** fuel order and tanker (`2026-12-02_fuel-order-tanker-pour.log`). Same spawn tick, `SetupDeliveryCars` moves 100 L from `ProductsInventory` to the truck, the driver gets out, the player turns `FuelWheel_C`, the pour runs 10 s, the driver walks back. `PC_FuelOrder:OrderFuel` never showed (native). Still open: the tanker reaching an exit, and a pour into a nearly full tank.
- [x] **Trace:** Rudy (2026-12-03, flow above). Entry, exit and reset are all Blueprint events that can be blocked; the walking pawn stays in the world. Was asked as (`YYYY-MM-DD_rudy-drive-dig.log`). Walk to the digger, enter, drive a few metres with and without boost, fill the bucket at a dune, empty it, exit, then press the reset button. Note the time of each step. `[Params]`: `PlayerCharacter_BP_C:InpActEvt_Interaction_F_K2Node_InputActionEvent_17`, `PlayerVehicle:PossesPlayerVehicle`, `PlayerVehicle:UnPossesPlayerVehicle`, `Digger_BP_C:ReceivePossessed`, `Digger_BP_C:ReceiveUnpossessed`, `Ruins:SetStageLevel`, `Ruins:AddRemoveRuinLevel`, `GSSFunctionLibrary:ResetDigger`. Settles the entry path for the seat lock, the exit path, and whether the walking pawn stays in the world (hidden) while driving.
- [ ] **Trace:** a stuck car. The 2026-12-03 attempt (36 s) never reached `GSSWheeledVehicle:Unstuck` or `TeleportToLocation`; the car just waited. `TryProgressUnstuck` runs every frame on every car, so it's always muted. Try again for a full minute, or skip: it only affects the snap bit card. Was asked as (`YYYY-MM-DD_stuck-car.log`). Stand in front of a car driving onto the forecourt for 20 s. `[Params]`: `GSSWheeledVehicle:TryProgressUnstuck`, `GSSWheeledVehicle:Unstuck`, `GSSWheeledVehicle:EnablePhysicsAfterUnstuck`, `NewVehicleMovementComponent:TeleportToLocation`, `CarHorn`.
- [x] **Trace:** a repair customer, partly (`2026-12-02_workshop-restore-upgrade.log` 35.461). `00_Vehicle_C:IsRepairQuest`, `VehiclePart:TryBroke` on three parts, `UpdateVehiclePart` on every part, `GoToCarRepair_C`. Still open: `VehicleStartSetup` was muted, and which parts end up `bIsBroken` (read it after spawn).
- [x] **Spawn trigger.** Not needed: `AIManager_BP_C:TrySpawnVehicle` fires every 6 to 15 s with no Blueprint parent (2026-12-03), so it comes from the spawn points' tick, which the tracer filters. `TrafficManagerSubsystem:UpdateCurrentTrafficImpact` pushes `AISpawnPoint:OnTrafficImpactUpdated` to each point and `TrafficSettings:GetSpawnTimeByTrafficImpact` sets the timing. Clients already block the spawn, so the trigger doesn't matter for sync. Was asked as (`YYYY-MM-DD_spawn-trigger.log`, can be folded into any other trace). Unmute `AISpawnPoint_BP_C:ReceiveTick` and `AISpawnPoint_BP_C:SetTime` and confirm they precede `AIManager_BP_C:TrySpawnVehicle`; also watch `AISpawnPoint:OnTrafficImpactUpdated` after a fuel price change.
- [ ] **Replica cars vanishing on clients** (`customers.md`): very likely `ExitPoint_BP_C`'s overlap destroying the client's replica, since replicas keep collision. `ClientAuthority` skips that overlap on clients since 2026-12-03; confirm with a client log (`skipped exit point removing a car`) that the cars stop vanishing.
- [ ] **Client order trucks.** The truck comes from the spawn tick that `ClientAuthority` blocks on clients, so a client's order probably gets no truck today; confirm with a client order. The plan is the host's own tick (`orders.md`). `remove_local_customers` does remove local delivery drivers on clients (static check above), which is what we want.
- [ ] **Delivery replica check (no tracer needed).** Half done 2026-12-03 (`gsscoop-client-20261203-204754.log`): the client showed the tanker (car 55, `OilTruck_BP_C`, driver `Delivery_NBM_Gasoline_v2_C`) and two products trucks (cars 57 and 177) with paint applied. Still open: the client's PC delivery status after a truck leaves. Original ask:** Host orders products and fuel in a session with a client. On the client: does the truck and tanker show up, drive in with a seated driver, park, and leave? Does the client's PC delivery status go back to idle after the host's truck leaves? Send both GSSCoop logs. Settles the `ComingVehicles` side effect.
- [ ] **Distance-based behaviour on the host.** `DriveFasterWhenFarAwayFromPlayer` and the significance flags use the host's player. Cars near a client but far from the host may drive faster or tick less. Check with two players far apart.
- [ ] What removes classes from `UAIManager.ComingVehicles`? No BP removes them; probably native.
- [ ] `AGSSGameState.bSpawnNewVehiclesIsBlocked`: no Blueprint uses it; try it as a client spawn switch only if blocking `TrySpawnVehicle` causes trouble.

### Randomness

- `00_Vehicle_C:SetupCarColors`: `RandomIntegerInRange`, `RandomFloatInRange` (paint pick, `WashableCarMesh.RandomCoatVal`). Handled by `CarPaint`.
- `AISpawnPoint_BP_C` event graph: `RandomFloatInRange(MinTime, MaxTime)` into `SetActorTickInterval` (spawn timing).
- `BTT_Drive_C` event graph: `RandomFloatInRange` (probably a debug colour or honk timing *(hypothesis)*).
- `BTT_MoveToVehicle_C` event graph: `NavigationSystemV1:K2_GetRandomLocationInNavigableRadius` (fallback walk target).
- `PathManager_BP_C` event graph: `RandomIntegerInRange` (`GenerateNav` / `ShowConnections`, likely debug).
- `Event_Bus_C:SpawnBus`: `RandomIntegerInRange` (tourist bus timing).
- Native: `AIManager:RandomVehicle`, `AIManager:RandomCustomerVehicleAndCharacter`, `AIManager:RandomCharacter`, `AIManager:RandomMachine`, `VehiclePart:TryBroke(ChanceToBroke, ...)`, `BackMask:AwardMoney` / `AwardProduct` / `AwardDecoration` (`customers.md`).

## Sources

- Traces: `research/traces/2026-12-01_register-checkout-params.log`, `research/traces/2026-12-01_pc-order-and-delivery.log`.
- Headers: `research/dumps/build-22000268-full/CXXHeaderDump/GSS2.hpp` (`AGSSWheeledVehicle`, `APlayerVehicle`, `ADigger`, `ATowy`, `ADesertCar`, `UNewVehicleMovementComponent`, `AAIVehicleController`, `UAIManager`, `AAISpawnPoint`, `AAIExitPoint`, `APathPoint`, `APathfindingManager`, `ARuins`, `AVehiclePart`, `UPC_FuelOrder`; structs `FSavedVehicles`, `FSavedRudy`, `FSavedTowy`, `FTruckDelivery`), `GSS2_enums.hpp` (`EDriveState`, `EVehicleOptymalizeType`, `EVehicleMovementState`, `EVehicleState`, `EVehicleMoveState`, `EVehicleType`).
- Bytecode: `research/dumps/build-22000268-full/bytecode/` `00_Vehicle_C`, `OilTruck_BP_C`, `ProductsTruck_BP_C`, `AIManager_BP_C`, `GoToFuelMagazine_C`, `BTT_Drive_C`, `BTT_LeaveCar_C`, `BTT_DriverToNextTarget_C`, `PathManager_BP_C`, `AISpawnPoint_BP_C`, `ExitPoint_BP_C`, `Digger_BP_C`, `DesertCar_C`, `GSSGameState_BP_C`, `Event_Bus_C`.
- Mod: `mod/GSSCoop/src/game/customers/replicas/CarReplicas.cpp`, `game/customers/CustomerActors.cpp`, `game/customers/ClientAuthority.cpp`.
