# Vehicles

> **Status:** draft (static: dumps and bytecode; customer car spawn and the delivery truck partly traced; tanker and Rudy not traced).
> **Sources:** `research/traces/2026-12-01_register-checkout-params.log` (car spawns 6.649, 7.582), `research/traces/2026-12-01_pc-order-and-delivery.log` (truck 11.8-99.1 s), `research/dumps/build-22000268-full` (headers, bytecode, object dump).
> **Needed by:** "Delivery truck arrival and unloading", "Fuel tank levels and tanker refills", and every card that shows a customer car (customers, fuel, car services).

## Summary

Every road vehicle is an `AGSSWheeledVehicle` (a PhysX `AWheeledVehicle`). AI vehicles (customer cars, the products truck, the fuel tanker, the parts truck, the tourist bus) all share the BP base `00_Vehicle_C`, are spawned by `UAIManager`, and are driven along a generated spline by the **driver's** behaviour tree (`BTT_Drive_C`), not by the car's own controller. The only player-driven road vehicle in the base map is **Rudy**, the digger (`Digger_BP_C`, a `APlayerVehicle`), used to clear sand dunes. `ATowy` (tow truck) and the RC car (`DesertCar_C`) are a DLC vehicle and a PC minigame.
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
| `UAIManager` / `AIManager_BP_C` | native / BP | Spawner (`TrySpawnVehicle`, `SpawnAICharacter`), vehicle pools, `SetupDeliveryCars`, `ComingVehicles` |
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
| `AGSSWheeledVehicle.VehiclesParts` (0x04B0), `AVehiclePart.bIsBroken` (0x0389) | array, bool | Parts and their broken state (repair customers) | `VehicleStartSetup` *(hypothesis: Repair branch calls `TryBroke`)*, repairs |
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
| save `FGameStateSave.FuelToDelivery` / `AirportFuelToDelivery` | float | Fuel ordered, not yet poured | `PC_FuelOrder:TryOrderFuel`, tanker |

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

### Products truck (traced, `pc-order-and-delivery.log`)

Details in `orders.md`. Vehicle side:

1. The order commit starts an async load; 2.7 s later native code spawns the truck (only `00_Vehicle_C:IsTouristBus` on `Default__ProductsTruck_BP_C` is visible, called from a muted parent). `TrySpawnVehicle` is not involved.
2. (11.839) `ProductsTruck_BP_C:ReceiveBeginPlay`, `VehicleInteractMode`, then `AIManager_BP_C:SetupDeliveryCars` then `AIManager:SetupDeliveryCars(Character, Vehicle)` (N). The BP override branches on `IsProductsDeliveryTruck`, `IsFuelDeliveryTruck`, `IsPartsDeliveryTruck`, `IsGarbageTruck`, `IsTouristBus`, `IsRVCamper`, ... and calls `LoadInventoryTruck` (products) or `InventoryComponent:AddFuel` on the truck inventory (tanker).
3. (12.839) `00_Vehicle_C:OnTimePassed` then `GSSFunctionLibrary:CreateObjectiveMarker` (truck marker).
4. (13.106) Driver seated (`VehicleEnteringFinished`), `VehicleInteractMode` off: the truck drives in (driving calls muted in this older trace).
5. (94.821) `BTT_LeaveCar_C:ReceiveExecuteAI` then `ProductsTruck_BP_C:VehicleInteractMode` only. No `StopDriving` / `ExitVehicle`: **the delivery driver stays in the cab** *(hypothesis: `StopDrivingNoExit`, muted)*.
6. (99.122) After unloading: `SetTruckDoorsOpen`, then `BTT_DriverToNextTarget_C` and the truck drives off.

### Fuel tanker (static only)

1. Fuel is ordered on the PC: `PC_FuelOrder:TryOrderFuel` / `OrderFuel(Vehicle)`. `VehicleToSpawn` is an `FName`, probably a row of `AGSSWorldSettings.DTDeliveryTrucks` (`FTruckDelivery {Vehicle, MarkerWidgetClass}`) *(hypothesis)*.
2. `AIManager_BP_C:SetupDeliveryCars`, fuel branch: `InventoryComponent:AddFuel` on the tanker's `ItemInventory`, amount from the pending order times a factor (`Multiply_FloatFloat`; reads `GSSGameState.ProductsInventory`, `AirportFuel`) *(hypothesis: the pending fuel is `FuelToDelivery`)*. Gives the driver `GoToFuelMagazine_C`.
3. `OilTruck_BP_C` event graph: attaches the hose nozzle (`K2_AttachToComponent`), reads `AIManager.ComingVehicles` and `ItemInventory.CurrentFuelCapacity`, and on `ReceiveDestroyed` cleans up.
4. `GoToFuelMagazine_C`: the driver walks to `FuelMagazine_C`, creates a marker, `UsePistol` on the tanker's `FuelPistolMagazine_C`, then on `TickObject` moves `AmountOfFuelPerTick` with `InventoryComponent:AddFuel` from the truck into the station tank until `MaxFuelCapacity`. `IsPlayerInteractionNeeded` and `FuelMagazine_C.Open` / `FuelWheel` suggest the player must open the valve first, unless an owned feature (`GSSGameState:CheckIfFeatureOwned`) skips it *(hypothesis)*. `OilTruck_BP_C:SpawnPouringSound` / `FadePouringSound` are the sound.
5. `FinishBeginTask` / `FinishEndTask`, then the truck leaves like the products truck.

### Rudy, the player's digger (static only)

1. The player looks at `Digger_BP_C` (`GetInteractionName`) and presses interact; `PlayerCharacter_BP_C`'s event graph calls `PlayerVehicle:PossesPlayerVehicle` and sets `PlayerVehicle.OriginalCharacter`.
2. The player controller possesses the digger: `Digger_BP_C:ReceivePossessed` (sets `GSS_InteractionManager:SetCurrentMode`, HUD widget, `GSSPlayerController:FlushPressedKeys`). `UGlobalEventSubsystem.OnPlayerEnterVehicle` fires *(hypothesis: from native `PossesPlayerVehicle`)*.
3. Driving: `PlayerVehicle:InputActionMoveForward` and friends feed PhysX (`SetThrottleInput`, `SetHandbrakeInput`). Boost heats the engine (`OverheatHandling`, `EngineCrash`, `EngineFix`); `StopIfFuelEmpty` and `InventoryComponent:AddFuel` manage its tank.
4. Digging: `HandleOverlappingSand` finds an `ARuins` (`Digger:SetOverlappedSandDune`); filling calls `Ruins:GetStageLevel` / `Ruins:SetStageLevel` and `Digger:SetIsFull`; emptying fires `OnExcavatorBucketEmptied`.
5. Exit: interact again; `Digger_BP_C:ReceiveUnpossessed` then `Controller:Possess` back on the original character *(hypothesis)*, `CoolEngineOnUnposses`, `FadeOutVelocityIfUnpossesed`.
6. `DiggerResetButton_BP_C:SimpleInteraction` then `GSSFunctionLibrary:ResetDigger` puts it back at its spawn.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `AI_Human_C:StartAI` | post (host) | Existing customer and car spawn detection (`CustomerShare`). Check whether delivery drivers pass here too |
| `AIManager:SetupDeliveryCars` | post (host) | **Delivery vehicle spawn detection.** Truck, driver and kind (`IsProductsDeliveryTruck`, `IsFuelDeliveryTruck`, ...) in one call. Send as a vehicle replica with a kind flag |
| `00_Vehicle_C:SetupCarColors` | post (host) | Read paint (done, `CarPaint`) |
| `00_Vehicle_C:VehicleStartSetup`, `VehiclePart:TryBroke` | post (host) | Setup type and which parts broke; needed by car services |
| `00_Vehicle_C:VehicleInteractMode` | post (host) | Parked flag. Clients need it so the replica's doors and fuel cap become interactable |
| `GSSWheeledVehicle:PreStartDriving` / `StartDriving` / `StopDriving` / `StopDrivingNoExit` | post (host) | Optional drive events (lamps, engine sound on replicas) |
| `NewVehicleMovementComponent:TeleportToLocation` | post (host) | Mark the next pose as a snap so clients don't smear the jump |
| `ExitPoint_BP_C:BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature` | skip (client) | **The client's own game destroys replica cars that reach an exit.** Skip it on clients, or turn off the replica's overlaps (`00_Vehicle_C:EnableOverlaps(false)`) |
| `NewVehicleMovementComponent:TryDestroyActorOnRoadEnd` | skip (client) | Second local despawn path |
| `ProductsTruck_BP_C:SetTruckDoorsOpen`, `TruckDoor_L_BP_C:SimpleInteraction` | post | Truck doors (`orders.md` `TruckDoor`) |
| `GoToFuelMagazine_C:StartTask` / `FinishBeginTask`, `OilTruck_BP_C:SpawnPouringSound` / `FadePouringSound` | post (host) | Tanker pour start and end; the tank level itself goes through `fuel.md` |
| `FuelWheel_C` interaction (name to trace) | pre (client) | Valve open request if the player must open it |
| `PlayerVehicle:PossesPlayerVehicle` | pre (client) | **Seat lock.** Block it and ask the host; run it when granted |
| `PlayerVehicle:UnPossesPlayerVehicle`, `Digger_BP_C:ReceiveUnpossessed` | post | Release the seat; stop streaming |
| `Ruins:SetStageLevel`, `Ruins:AddRemoveRuinLevel` | pre (client) / post (host) | Dune changes are world state: the client asks, the host applies and broadcasts |
| `GSSFunctionLibrary:ResetDigger` | pre (client) | Route to the host or to the current driver |
| `AIManager_BP_C:TrySpawnVehicle` and the other spawn entries | skip (client) | Existing (`ClientAuthority`) |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| When and what AI vehicle spawns, its class, paint, setup, broken parts | host (all RNG) | Spawn an inert replica from the host's message |
| AI route, speed, parking spot, stuck handling, teleports | host | Follow `AiTransforms`; no BT, no physics, no `NewVehicleMovementComponent` |
| AI vehicle despawn | host | Skip local exit and road-end destroys; remove on `CustomerGone` |
| Delivery truck cargo, doors, unloading | host (`orders.md`) | Apply results |
| Tanker pouring and the station tank | host | Show the hose and sound; apply the tank level (`fuel.md`) |
| A client's own order truck | **open**: today only the ordering machine has it (README) | See Open questions |
| Who sits in Rudy | host (first request wins) | Wait for the grant, else "in use" |
| Rudy's motion, bucket, engine state | **the driving player** | Others show a kinematic replica from the driver's stream |
| Dune stages, Rudy's fuel and save fields | host | Apply broadcasts |

## Sync design (draft)

The customer car path (`CustomerSpawn` with a car, `AiTransforms`, `CustomerGone`) already covers spawn, motion and removal of any AI vehicle that has a driver. New messages:

| Message | Dir | Channel | Fields |
|---|---|---|---|
| VehicleSpawn (or a `kind` byte added to `CustomerSpawn`) | host to all | reliable | `u32 vehicleNetId`, `u32 driverNetId`, `u8 kind` (customer, products, fuel, parts, bus), `str vehicleClass`, `u8 setup`, pose, paint |
| VehicleState | host to all | reliable | `u32 vehicleNetId`, `u8 flags` (interact mode, lamps, alarm, hood open, doors L/R), `u8 nBroken`, `nBroken x str partName` |
| AiTransforms (existing) | host to all | unreliable | add a snap bit for teleports |
| TankerPour | host to all | reliable | `u32 vehicleNetId`, `u8 state` (start, stop), `f32 truckFuelLeft` |
| SeatRequest / SeatResult | client to host / host to all | reliable | `str vehiclePath` (world-placed, e.g. `Digger_BP_3`) or `u32 netId`, `u8 playerId`, `u8 enter`, `u8 granted` |
| PlayerVehicleTransform | driver to host, relayed | unreliable-sequenced | `u8 playerId`, `u32 seq`, `f64 time`, pos, rot, vel, `f32 bucket` (`CurrentHoldDistance`), `u8 flags` (boost, full, handbrake) |
| RuinStage | host to all | reliable | `str ruinPath`, `i32 stage` (owned by `world.md` / `building.md` once written) |

Identity: spawned vehicles use mod net ids; world-placed ones (Rudy) use their actor path. `AGSSWheeledVehicle.VehicleID` could map saved cars across save/load and join *(hypothesis)*.

## Open questions / next traces

- [ ] **Trace:** products delivery with the current tracer Keep list. Order one item on the PC and wait for the truck to arrive and leave. Watch what calls `00_Vehicle_C:IsTouristBus` on the class default (the native spawner), whether `AI_Human_C:StartAI` runs for the driver, `GSSWheeledVehicle:PreStartDriving`, `BTT_Drive_C:ReceiveExecuteAI`, `GSSWheeledVehicle:StopDrivingNoExit`, and the destroy at `ExitPoint_BP_C`.
- [ ] **Trace:** fuel order and tanker. Order 100 fuel on the PC Fuel tab, walk to the fuel magazine, open the valve if asked, wait until the tanker leaves. Watch `PC_FuelOrder:TryOrderFuel`, `PC_FuelOrder:OrderFuel`, `AIManager:SetupDeliveryCars`, `GoToFuelMagazine_C:InitializeTask` / `StartTask` / `FinishBeginTask`, `InventoryComponent:AddFuel`, `FuelWheel_C` interaction, `OilTruck_BP_C:SpawnPouringSound`.
- [ ] **Trace:** Rudy. Walk to the digger, enter, drive a few metres with and without boost, fill the bucket at a dune, empty it, exit, then press the reset button. Watch `PlayerVehicle:PossesPlayerVehicle`, `Digger_BP_C:ReceivePossessed` / `ReceiveUnpossessed`, `PlayerVehicle:UnPossesPlayerVehicle`, `Ruins:SetStageLevel`, `Ruins:AddRemoveRuinLevel`, `GSSFunctionLibrary:ResetDigger`. Does the player pawn stay in the world (hidden) while driving?
- [ ] **Trace:** a stuck car. Stand in front of a car driving onto the forecourt for 20 s. Watch `GSSWheeledVehicle:TryProgressUnstuck`, `GSSWheeledVehicle:Unstuck`, `GSSWheeledVehicle:EnablePhysicsAfterUnstuck`, `NewVehicleMovementComponent:TeleportToLocation`, `CarHorn`.
- [ ] **Trace:** a repair customer. Wait for a car whose setup is Repair (unlock the garage first). Watch `00_Vehicle_C:VehicleStartSetup`, `VehiclePart:TryBroke`, `VehiclePart:UpdateVehiclePart`.
- [ ] **Trace:** spawn trigger. Unmute `AISpawnPoint_BP_C:ReceiveTick` and `AISpawnPoint_BP_C:SetTime` and confirm they precede `AIManager_BP_C:TrySpawnVehicle`; also watch `AISpawnPoint:OnTrafficImpactUpdated` after a fuel price change.
- [ ] **Replica cars vanishing on clients** (`customers.md`): very likely `ExitPoint_BP_C`'s overlap destroying the client's replica, since replicas keep collision. Confirm with a client log at exit points.
- [ ] **Client order trucks.** Today a client's truck exists only on that client. Options: the ordering machine owns the truck and streams it through the host, or the host spawns its own truck class at the same time. Also check that `remove_local_customers` (client start) doesn't kill a client's own delivery driver if drivers are `AI_Human_C`.
- [ ] **Distance-based behaviour on the host.** `DriveFasterWhenFarAwayFromPlayer` and the significance flags use the host's player. Cars near a client but far from the host may drive faster or tick less. Check with two players far apart.
- [ ] What removes classes from `UAIManager.ComingVehicles`? No BP removes them; probably native.
- [ ] `AGSSGameState.bSpawnNewVehiclesIsBlocked` as a simpler client spawn switch.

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
