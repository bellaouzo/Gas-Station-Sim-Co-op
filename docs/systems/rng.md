# Randomness audit

> **Status:** mapped (open: broken parts on a repair replica, traffic events, the lottery; see the open questions).
> **Sources:** `research/dumps/build-22000268-full/bytecode/` (every `call` to `KismetMathLibrary:Random*`, `KismetArrayLibrary:Array_Shuffle` / `Array_Random`, `NavigationSystemV1:K2_GetRandomLocationInNavigableRadius`, and BP calls to native functions with Random/Chance in the name), `CXXHeaderDump/GSS2.hpp` and `GSS2_enums.hpp` (native names and fields), `research/traces/*.log` (timing; replicas from `2026-12-03_client-replica-rolls.log`, `2026-12-03_client-replica-tick-unmuted.log` and the host's `2026-12-03_host-station-open.log`), `mod/GSSCoop/src/game/customers/ClientAuthority.cpp` (`k_rules`), the "Randomness" sections of the other files in this folder.
> **Needed by:** every sync card that touches a random outcome; the client suppression list (`docs/adr/0002-client-suppression.md`).

## Summary

The game rolls dice in 53 Blueprint classes (86 calls in 68 functions) and in many native functions that bytecode can't see. There is no `RandomStream`, no `SeedRandomStream` and no `*FromStream` call in any Blueprint, and no `FRandomStream` field in `GSS2.hpp`, so every roll uses the global unseeded RNG (hypothesis for the native side). A shared seed won't keep machines in step: **every roll that changes shared state is made on the host, blocked on clients, and its result is sent.** Rolls that only change looks or idle animation may differ per machine.

## Plan categories

- **(a) host-only:** block on clients (a `k_rules` entry, or the site never runs there because its caller is blocked or only exists on the host) and replicate the result. The generic pieces are:
  - **spawn sync:** the host announces a spawned actor with everything rolled for it (`CustomerSpawn` is the model).
  - **field mirror:** the host reads the rolled fields after the roll and the client writes them onto its copy (`CarPaint`, the planned `TrunkLoot` and `VehicleState`).
  - **call forwarding:** the host forwards the call with its arguments and the client makes the same call, for results that are hard to copy field by field (`GSSFunctionLibrary:SpawnEvent(PC, EventTime)` for events).
- **(b) cosmetic:** fine to differ per machine.
- **(c) unknown:** needs a trace or a closer read before deciding.

"Blocked" below means: today, on a client with `ShareCustomers=on`, the site does not run (directly in `k_rules`, or its only caller is). "Host AI" means the site runs inside a customer task or behaviour tree task, which only the host runs: client replicas have no AI controller and run no tasks.

## Sites

### Customers and AI (`customers.md`)

| Site | Rolls / decides | When | Reaches clients today | Plan |
|---|---|---|---|---|
| `AIManager:RandomCustomerVehicleAndCharacter`, `RandomVehicle`, `RandomCharacter`, `RandomMachine` (native) | Car and character class | spawn | Blocked (`TrySpawnVehicle`, `TrySpawn*Customer`, `Spawn*Customer` rules). Sent in `CustomerSpawn` | (a) done |
| `AIManager:GenerateRandomTasks`, `GenerateRandomTaskType` (native; `ChanceCarWash`, `ChanceFuel`, `ChanceRepair`, the `*Percent` fields, `FSpecificShoppingTypeTask.PercentChance`) | Visit type and task list | spawn | Blocked with the spawn. Setup in `CustomerSpawn.vehicleSetup`, tasks in `CustomerTask` | (a) done |
| `AISpawnPoint_BP_C:ExecuteUbergraph_AISpawnPoint_BP` | `RandomFloatInRange(MinTime, MaxTime)` into `SetActorTickInterval`: the spawn timer | BeginPlay (4 hits in traces) | Runs on clients, but the spawn it times is blocked | (a) already harmless |
| `TakeProduct_Base_C:GenerateShoppingList` | Item count (`MinItems`..`MaxItems`), `Array_Shuffle` of the product group, per-product `Chance` | task start (27 hits) | Host AI. Results arrive as `ShelfStock` and `CheckoutBasket` | (a) done |
| `TakeProduct_Base_C:Chance Roll` | `RandomFloatInRange` for each product roll | inside `GenerateShoppingList` (39 hits) | Host AI | (a) done |
| `TakeProduct_Base_C:PickSpecificShelf` | Which valid shelf to walk to | task start, recheck (15 hits) | Host AI. `CustomerTask.targetNetId` | (a) done |
| `TakeFuel_C:ExecuteUbergraph_TakeFuel` | `RandomFloatInRange` / `RandomIntegerInRange`: the fuel wanted (`AICharacterBase.FuelAmount`) and a pump or queue pick (hypothesis) | task start | Host AI. `CustomerTask.fuel` (protocol 22) | (a) done |
| `GoToCash_C:OnTaskSuccess`, `OnTaskFailure` | Reaction action or dialog id (`OnStartActionAnim` / `OnStartDialogAnim`) | checkout end | Host AI. `CustomerAnim` | (a) done |
| `GoToCarRepair_C`, `GoToCarWash_C`, `BP_BuyIceCream_C` ubergraphs | `RandomIntegerInRange`, probably the reaction anim id like `GoToCash_C` (hypothesis) | task end | Host AI. `CustomerAnim` | (a) done (hypothesis) |
| `GoToBusStop_C:ExecuteUbergraph_GoToBusStop` | `RandomIntegerInRange`: tourist count or montage (hypothesis); spawns them with `AIManager:SpawnAICharacter` | bus task | Host AI. Tourists should reach clients through `StartAI` and `CustomerSpawn` (untested) | (a) check with a bus trace |
| `GoPanic_C:SelectRandomPanicPoint`, `FindPanicPoint` | `Array_Random` over panic points | panic task | Host AI. Movement via `AiTransforms` | (a) done |
| `BTT_MoveToVehicle_C` event graph | `K2_GetRandomLocationInNavigableRadius`: fallback walk target | behaviour tree (401 hits) | Host AI. `AiTransforms` | (a) done |
| `BTT_Drive_C` event graph | `RandomFloatInRange` next to `MoveAlongSpline` and a box trace (speed or wait jitter, hypothesis) | driving (47 hits) | Host AI. `AiTransforms` | (a) done |
| `AICharacterBase:SpawnTrashByCustomer(DeltaTime)` (native; `AGSSGameState.TrashDropChance`, `GetRandomTrashItemClass`, `GetRandomToiletTrashItemClass`) | Whether a customer drops trash, and which | per frame, from `AIHumanBase_BP_C:ReceiveTick` (muted in traces) | Runs on replicas every frame (`client-replica-tick-unmuted.log`), but in 300 s on the client no `00_TrashItem_C` or `Dirty_Feet_C` spawned, against 1 trash and 2 footprints in 355 s on the host. Host trash and dirt are sent (`LitterSpawn`, `maintenance.md`) | (a) done: spawn sync of the host's trash; no block needed so far (client-only litter would show up as a `LitterAnnounce` in the client log) |
| `AIHumanBase_BP_C:ExecuteUbergraph_AIHumanBase_BP` | `RandomIntegerInRange`, `RandomFloatInRange` near the footprint and trash logic (which branch is unknown) | tick | Runs on replicas. Footprints follow a customer stepping in trash (`00_TrashItem_C:OnAiCharacterOverlap`, 8 on the host, 0 on the client): replicas don't trigger that overlap, so they never get dirty feet | (b) on replicas |
| `00_MaskBack_C:RandomAwards` calling `BackMask:AwardMoney`, `AwardProduct`, `AwardDecoration` (native) | Trunk money, products, decorations | car BeginPlay (93 hits, every trunk car) | Blocked on clients (`ClientAuthority`); the host's trunks are sent (`TrunkShare`, `customers.md` "Implemented: trunk loot") | (a) `TrunkLoot` |
| `00_MaskBack_C:ExecuteUbergraph_00_MaskBack` | `RandomIntegerInRange` plus `CollectibleItemsManager:RandomCards` (native): collectible cards in the trunk | car BeginPlay (93 hits) | Runs only inside `RandomAwards`, so it stops with that block (0 calls in `2026-12-03_client-replica-rolls.log`); the host's cards are sent | (a) `TrunkLoot.cards` |
| `ABackMask.LockDifficulty`, `AvailableLockPicks` (set by `SetLockDifficulty`, `SetAvailableLockPicks`) | Lock strength (may be rolled natively, hypothesis) | car BeginPlay | Sent with both lock copies (`ABackMask` and `BP_LockComponent_C`) | (a) `TrunkLoot` |
| `BP_Lockpicking_C:LockSetup`, `Picklock_C:ExecuteUbergraph_Picklock` | `RandomFloatInRange`: pin layout of the lockpick minigame | interaction | Local to the player picking | (b) the minigame; (a) its outcome (opened, picks used) |
| `GoToCinema_C:ExecuteUbergraph_GoToCinema` (Drive-in DLC) | `RandomFloat`, `RandomFloatInRange`, `RandomIntegerInRange`: seat, timing, leave (hypothesis) | cinema task | Host AI | (a) done if cinema customers spawn like others (untested) |
| `GoToCinema_C:TrySpawnOilSpill` | `RandomFloat` against `DA_CinemaCustomers.TrashDecalChance`: an oil spill decal | cinema task | Host AI. The decal is not sent | (a) spawn sync with maintenance |
| `ADLCDriveInCinemaManager:TrySpawnTrash(SpawnTransform, bDecal)`, `UDA_CinemaCustomers` chances (`SpawnTwoCustomersChance`, `TrashDropChance`, `SecondTrashDropChance`, ...) (native) | Cinema arrivals and trash | cinema schedule (hypothesis) | Unknown | (c) |
| `UDA_CinemaTickets` chances (`FakeTicketChance`, `NoTicketChance`, `ValidatorStuckChance`, ...) (native) | Ticket check minigame content | per cinema customer | Unknown | (a) hypothesis: rolled per customer, so host-only |
| `UBuyIceCream:UpdateCurrentOrder` (native) | The ice cream order: cone size and flavours (hypothesis, `machines.md`) | customer at the stand's counter | Host AI; replicas never run it. Not sent: a client serving the stand would need the order | (a) send `OrderList` with "Ice cream stand sync" |
| `ALotteryMachine:BuyTicket` (native; `FLotteryPredefinedSettings.Chance`) | Whether a ticket wins (hypothesis) | `TakeLotteryTicket_C` task | Host AI. The machine's state, earnings and winner reach clients as `LotteryScreen` | (a), done by `LotteryShare` |
| `Lottery_WBP_C:UpdateWinState` | `RandomInteger`: the winner name shown | lottery end | Runs on the host only: a client's screen shows the host's `CurrentNameIndex` through the load path | done by `LotteryShare` |
| `ANS_ShowCashProduct_C:Received_NotifyBegin` | Which product mesh the customer holds up at the register | anim notify | Runs on replicas from `CustomerMontage` | (b) |
| `NPC_NBM_Male_AnimBp_C`, `NPC_NBM_Female_AnimBp_C` (`RollForRandomIdles` and ubergraph), `NPC_Ai_MasterAnimBp_C` (`HandleIdles`, ubergraph), `NPC_AnimationManager_C` (`CalculateIdleRandomChance`, ubergraph), `UHumanAnimInstance:ActivateRandomQueueIdlePose` | Idle fidgets and queue poses | anim tick (135 hits) | Local | (b) |
| `AN_NPC_Rv_ShootGun_C:Received_Notify` (RV DLC) | `Array_Random`: target picked in an anim notify (hypothesis) | anim notify | Local | (b) (hypothesis) |
| `Joe_AnimBP_C:HandleSittingMontages` (Airstrip DLC) | Sitting montage | anim | Local | (b) |

### Vehicles (`vehicles.md`)

| Site | Rolls / decides | When | Reaches clients today | Plan |
|---|---|---|---|---|
| `00_Vehicle_C:SetupCarColors` (`AWashableCarMesh.RandomCoatVal`) | Paint colour and coat | car BeginPlay (57 hits) | Replicas roll, then `CarPaint` overwrites them from `CustomerSpawn` | (a) done |
| `00_Vehicle_C:ExecuteUbergraph_00_Vehicle` calling `VehiclePart:TryBroke(ChanceToBroke, RequirmentGarageLevel)` (native) | Which parts are broken on a repair car (`AVehiclePart.bIsBroken`) | spawn, after `00_Vehicle_C:IsRepairQuest`, one `TryBroke` per candidate part (traced on the host: `2026-12-02_workshop-restore-upgrade.log` 35.461; the parent was muted, probably `VehicleStartSetup`) | **Not blocked; overwritten.** A repair replica still rolls its own, and the host's `GarageCar` (protocol 34) sets every part's `bNeedsFixing` and `bIsBroken` to the host's (`garage.md`) | (a) done |
| `PathManager_BP_C:ExecuteUbergraph_PathManager_BP` | `RandomIntegerInRange` next to `DrawDebugLine` and `GenerateNavLinks` | debug | Local | (b) debug |

### Random events (`quests.md`, `time.md`)

| Site | Rolls / decides | When | Reaches clients today | Plan |
|---|---|---|---|---|
| `Event_Thief_C:ExecuteUbergraph_Event_Thief` | Whether the thief comes | hour (23 hits) | Blocked (`Event_Thief_C:CustomEvent`). The host's note goes out as `ThiefLoot` (`quests.md`, "Implemented: the thief's note") | (a) done for the roll |
| `WBP_MagazineThief_C:StealProducts` | Which warehouse slots are emptied (50 % each, at most four) | thief widget (host only) | Blocked with the event, and blocked itself on clients (`ThiefShare`). `StealProducts` calls `InventoryComponent:RemoveSoftItem` on `GSSPlayerState.ItemInventory`, which is the warehouse (`shop.md`, confirmed at runtime). `WarehouseShare` polls it, so the loss reaches clients as `WarehouseStock` | (a) done |
| `Event_NewEmployee_C:RandomEmployees` | Offered job candidates | every load (`InitializeEvent`, traced), midnight (2 hits), central shop level change | **Blocked on clients** (`RandomEmployees` itself, so the load and level-change rolls too; the host's list is mirrored, see `workers.md`, "Implemented: hiring and the schedule on clients") | Done: block `RandomEmployees` on clients; field mirror `CurrentEmployee` |
| `Event_Bus_C:SpawnBus` | Whether a tourist bus comes; writes `AIManager.ComingVehicles` | game minute (`OnGameTimeUpdated`) | Blocked (`OnGameTimeUpdated`). The host's bus, driver and tourists come as customers (untested, `events.md`) | (a) done for the roll |
| `Event_Denis_C:ExecuteUbergraph_Event_Denis`, `UDenisTask:FindWallToPaint` (native) | When the graffiti NPC comes, which house, which wall | game minute | Blocked (`OnGameTimeUpdated`). The host's graffiti decals go through the litter sync (`events.md`); Dennis himself only if the customer sync sees him (hypothesis) | (a) done for the roll |
| `DenisDecal_C:ExecuteUbergraph_DenisDecal` | Graffiti material | decal BeginPlay | A litter copy gets the host's `ArrayIndex` before BeginPlay (`maintenance.md`, "Implemented: graffiti look") | (a) done |
| `Event_Sandstorm_C:ExecuteUbergraph_Event_Sandstorm` | When a sandstorm starts; calls `SpawnEvent` for `Event_SandstormSpawn_C` | game minute | Blocked (`OnGameTimeUpdated`). The client runs the host's `Event_SandstormSpawn_C` from `GameEvents` (`events.md`) | (a) done (untested) |
| `P_Sandstorm_BP_C:SelectSandPiles`, ubergraph `RandomIntegerInRange`, `RuinSpawner:TrySpawnRuin` (native) | Which sand piles and ruins appear | during a sandstorm | `SelectSandPiles` blocked on clients; the host's ruins are sent as `RuinState` and spawned with `TrySpawnRuin` (`events.md`) | (a) done (untested) |
| `URushHourEvent:PickRandomHour` (`SelectedHour`), `UTrendingEvent:PickMoviesToEvent`, `UDA_CinemaEvents.TrendingEventChance` / `RushhourEventChance` (native, Drive-in DLC) | Rush hour and trending movies | daily (hypothesis) | Unknown | (a) hypothesis; field mirror |
| `UTrafficManagerSubsystem:TryScheduleNextTrafficEvent` (native; `FTrafficEventData.ChancesToOccur`) | Next traffic event, which changes spawn rate | native only: no Blueprint calls it (only `StationTrafficMeter_Widget_C`, `WBP_TrafficStats_C` and `WBP_FactorRow_C` read the result), and it appears in no trace, midnight included, so it is called from C++ where hooks can't see it | **Not blocked** (hypothesis). The host's event drives spawns; the client's traffic meter may show its own | (a) can't be blocked from a hook; mirror `CurrentTrafficEventID`, `UpcomingTrafficEventID` and both start times (subsystem 0x0060 to 0x0088) host to client, overwriting the client's own pick |
| `URenownTidalWave.ChanceToAngerVolcano`, `ChanceToPleaseVolcano` (native) | Renown swings | renown events | Unknown | (c) |
| `UPostGameChallengesDataAsset` (`Min/MaxTimeBetweenPostGameChallenges`, `LateGameChallengesLowPopularity` / `HighPopularity`) (native) | Post-game challenge timing and choice | late game | Unknown | (c), likely (a) |
| `UActionManagerSubsystem:TriggerRandomNPCDialogue`, `UDialogueGraph:GetRandomDialogueIDByType` (native) | Which NPC line plays | NPC talk | Unknown | (c), likely (b) |

### Workers (`workers.md`)

| Site | Rolls / decides | When | Reaches clients today | Plan |
|---|---|---|---|---|
| `Employee_Cash_C`, `Employee_Fuel_C`, `Employee_IceCreams_C` ubergraphs | `RandomFloatInRange`: work delay (`RandomTimeKamil`, hypothesis) | per job | **Not blocked.** A joined client loads the host's save, so it runs its own copy of every host worker | (a) freeze the client's copies (block the job `StartTask` / `TickObject`), pose them from the host |
| `AICharacterBase:CalculateHappyAngry` with `FEmployeeStatByLevelStruct.HappyPercentChance`, `AngryPercentChance` (native, no Blueprint caller) | Whether a served customer turns happy or angry | per service (hypothesis) | Runs wherever the employee runs | (a) host only once the client's copies are frozen |
| `ShiftsManager:NextShiftStartsCheck` | Shift change (not known to roll) | hour | Blocked | (a) done |

### Maintenance, building and world (`maintenance.md`, `carwash.md`, `building.md`, `world.md`)

| Site | Rolls / decides | When | Reaches clients today | Plan |
|---|---|---|---|---|
| `Dirty_Feet_C:ExecuteUbergraph_Dirty_Feet` | Footprint decal material | decal BeginPlay (5 hits) | Local | (b) the look; the spawn itself is (a), done with `LitterSpawn` (the client's copy may pick another material) |
| `Mask_Decal_C:ExecuteUbergraph_Mask_Decal` | Decal material | decal BeginPlay | Local | (b) |
| `CarWash_Trash_01_C:ExecuteUbergraph_CarWash_Trash_01` | Trash tint | BeginPlay | Local | (b) |
| `ACarWash:SpawnTrash`, `ARuins:SpawnTrash` (native), `ARuinSpawner:TrySpawnRuin` | Trash class and place (hypothesis) | car wash use, digging | Runs wherever the car wash or dig runs | (a) the trash is shared by `LitterSpawn` (host) or `LitterAnnounce` (a client's own); the car wash pressure is not |
| `WBP_WallPaint_C:TrySpawnDirtyPaintDecal` and ubergraph | `RandomPointInBoundingBox`, `RandomFloatInRange`: paint splatter decals while painting a wall | interaction (painting player) | Spawned only on the painter's machine | (a) spawn sync with building, or (b) if the splatter isn't saved |
| `BP_CeilingGrime_C:UserConstructionScript` | Grime placement and look | construction | Local | (b) (hypothesis: not saved state) |
| `DemoMapka_C:AddPartWithRandomSettings` | Junkyard part stats from the level's debug keys | debug | Local | (b) debug (hypothesis) |
| `MagazineShelf_C:ExecuteUbergraph_MagazineShelf` | `RandomIntegerInRange` into `SetStaticMesh`: which magazine mesh fills each slot | inventory update (30 hits) | Local | (b) |
| `APartySpotTable:RandomItem` (native; `FProductAmount.RandomAmountMin/Max`) | Party table products and amounts | party spot refill | Unknown | (a) hypothesis; field mirror |

### Ambient and UI (all (b))

`BP_Bird_Spline_C` and `BP_Fish_Spline_C` (construction and ubergraph: flight paths), `Coyotte_C` (howl timing, `RandomTImeStart` / `RandomTimeEnd`), `Light_Base_C` (`Flicker`, `Recalculate`, ubergraph), `Ultra_Dynamic_Sky_BP_C` (cloud density; visible weather, could become a mirrored field later), `OpenGasStation_Logo_C` (sign flicker), `FUEL_AIR_CLOCK_C` (gauge jitter), `SPLAT_SCREEN_WBP_C` and `Splat_Generator_Widget_C` (screen splats).

### Shop and prices (`shop.md`, `orders.md`, `money.md`)

| Site | Rolls / decides | When | Reaches clients today | Plan |
|---|---|---|---|---|
| `ACashShop` belt (`Min/MaxBeltTimeToSpawnNextItem`, `FindSpawnTransformForItem`) (native, hypothesis) | Belt timing and item position in the checkout minigame | per item | Local to the serving player | (b) the minigame; (a) its result (`CheckoutResult`) |
| `GSSGameState:GetProductBuyPrice(Curve, DayOffset)`, `GetFuelBuyPrice(FuelType, DayOffset)` | Buy prices from curves keyed by day; no random call found | on read | Same on every machine once the day matches: it samples the item's `ProductBuyPriceCurve` (`UCurveFloat`) at the day, and no random price field exists (`orders.md`) | none |
| Sell prices (`SetFuelSellPrice`, shelf prices) | Player-set, not random | interaction | Covered by their own syncs | none |
| `ULevelTeleporterDataAsset.AverageIncomeRecievedFluctuation` (native) | Income fluctuation for a teleporter event (hypothesis) | event | Unknown | (c) |

No order, delivery or market Blueprint calls a random function.

### DLC managers (native only, all hypothesis)

| Site | Rolls / decides | Plan |
|---|---|---|
| `UAirportScheduleManager`: `RandomPlaneRandoms`, `RandomPilotRandoms`, `RandomPlayerRandoms`, `RandomPlaneExclusives`, `RandomCountrySpecific`, `RandomCallSign`, `RandomPlaneToCancel`, `CreatePlaneEntry(..., bShuffleGeneratedItems)`; `SpecialItemChance`, `AdditionalStackChance`, `OtherPlaneExclusiveChance`, `ChancesOfFlightCanceling` | Airstrip flight schedule, cargo and cancellations | (a) field mirror of the schedule |
| `ATradingAirplane:RandomColors`, `RandomGraditudeItem`, `LoadPilot(RandomCharacter, RandomHair, RandomBeard, ...)`; `AAirplane:RandomGraditudeItem`; `ADLCAirstripManager.BeardChance` | Plane look, pilot look, thank-you item | (a) send with the plane spawn |
| `AAirstripRandomDialoguesManager` (saved as `FSavedRandomDialoguesManager`), `AJoeCrashManager.CurRandomHour`, `AMinigame_MarshalWands:PlayRandomJoeDialog`, `AJoeCharacter:PlayRandomJoeDialog` | Joe's calls and crash hour | (a) for the call schedule and crash hour; (b) for dialog lines |
| `AAirplane_TapingMinigame:GenerateRandomPlaneParts`, `AFlightControlManager:RandomSequence`, `UAirportFuelMinigameWidget.RandomFuel` | Minigame content | (b) per player; (a) the result |
| `ADLCTradingSystemManager` (`ChanceTiers`, `CurrentChance`, `UpdateChanceValue`), `FTradingBoost.ChancesOfAppearing` | Trading tiers and boosts | (a) |
| `UContractsManager:RandomDeliveryTier`, `RandomDeliveryRewards`, `ContractAppearance` (saved); `USpecialContract:RandomTier`, `RandomCarParts`, `RandomCarPart`, `RandomPerformanceStats`, `RandomPaintData`, `RandomGearsNumber`, `RandomDecals`, `RandomContractCode`; `UWrecksCollectionContract.CustomizableWreckChance`; `UJunkyardWrecksDataAsset` spawn and rust chances | Junkyard contracts and wreck parts | (a) field mirror of contracts and wreck parts |
| `URVBookingManager:GenerateRandomCustomers`, `GenerateRandomCustomer`, `GenerateRandomGuestServices`, `GenerateRandomMusicTypes`, `GenerateRandomResourceCosts`; `FGuestServiceData.ChanceToSpawn`; `FRVGuestTypeProperties.ChanceToAppear` | RV bookings | (a) |
| `ARailsForShootingRange:RollRailType`, `RandomDirection`; `UShootingRangeSettings.RandomizeRailsType*`, team spawn percents | Shooting range targets | (b) per player, or (a) if two players share a round |
| `URentalServiceValues:RandomRentingDuration`, `RandomEquipmentMesh`, `RandomEquipmentMaterial`, `GetDeathChance`; `ARentalSpot.DeathChanceMultipliers` | Rental length, gear look, gear breaking | (a) |
| `AShark:RandomAttackValues`, `AWaterVehicle:RandomWetSuitColorsSet`, `UChunchumanchuSubsystem:SpawnRandomFuelCustomer`, `UWaterVehicleFuelMiniGame.RandomFuel` | Water DLC | (a) for spawns; (b) for looks |

`UGSSFunctionLibrary:GetRandomInt32InRange` and `GetRandomFloatInRange` exist but no Blueprint calls them, so their callers are native.

## State

The rolled results that must match. Field names and offsets live in the system files.

| Where | Meaning | Rolled by |
|---|---|---|
| `ABackMask.ItemInventory`, `CollectiblesItemsInventory`, `LockDifficulty`, `AvailableLockPicks` | Trunk loot and lock | `RandomAwards`, `RandomCards` |
| `AVehiclePart.bIsBroken` (per part of `AGSSWheeledVehicle.VehiclesParts`) | Repair job | `TryBroke` |
| `AIManager.ComingVehicles` | Queued special vehicles (bus) | `Event_Bus_C:SpawnBus` |
| `AGSSGameState.ActiveEvents`, `GSSEventsTime` | Live events and their timers | event ubergraphs, `SpawnEvent` |
| `UTrafficManagerSubsystem.CurrentTrafficEventID`, `UpcomingTrafficEventID`, start times | Traffic events | `TryScheduleNextTrafficEvent` |
| `URushHourEvent.SelectedHour` | Cinema rush hour | `PickRandomHour` |
| `ALotteryMachine.LotteryState`, `CurrentEarnings`, `CurrentNameIndex` | Lottery machine | `BuyTicket`, `UpdateWinState` |
| Trash, footprint, graffiti, oil spill and ruin actors | Dirt and rubble | `SpawnTrashByCustomer`, `TrySpawnOilSpill`, Denis, sandstorm, `TrySpawnRuin` |

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `00_MaskBack_C:RandomAwards` | none (host) | Shipped: the host polls its cars' trunks instead and sends `TrunkLoot` after the car's `CustomerSpawn` |
| `00_MaskBack_C:RandomAwards` | block (client) | Shipped; `RandomCards` is only reached from it |
| `00_Vehicle_C:VehicleStartSetup` / `VehiclePart:TryBroke` | post (host) | Read broken parts, send `VehicleState` |
| `VehiclePart:TryBroke` | pre (client) | Block on replicas |
| `AICharacterBase:SpawnTrashByCustomer` | pre (client) | Not needed: replicas call it but spawned nothing in the client trace. Block `AIHumanBase_BP_C:ReceiveTick` on replicas only if client-only litter shows up |
| `Event_Bus_C:SpawnBus`, `Event_Denis_C:ExecuteUbergraph_Event_Denis`, `Event_Sandstorm_C:ExecuteUbergraph_Event_Sandstorm` | pre (client) | Block. Blocking the ubergraph also blocks the event's other logic, so prefer the minute handler once a trace names it |
| `GSSFunctionLibrary:SpawnEvent` | post (host) / pre (client) | Forward host spawns; block local ones |
| `RuinSpawner:TrySpawnRuin` | pre (client) / post (host) | Block on clients; send ruins |
| `UTrafficManagerSubsystem` fields `CurrentTrafficEventID` .. `UpcomingTrafficEventStartTime` | poll (host) | No hook reaches `TryScheduleNextTrafficEvent` (called from C++). Poll the fields on the host and write them on clients |
| `LotteryMachine:BuyTicket` | post (host) | Mirror the machine's state |

## Authority plan

| Decision | Who decides | Clients do |
|---|---|---|
| Customer spawn, tasks, shopping list, fuel wanted, reactions | host | Already blocked; apply `CustomerSpawn`, `CustomerTask`, `CustomerAnim` |
| Trunk loot, lock, broken parts of replica cars | host | Block the local roll or overwrite it from `TrunkLoot` / `VehicleState` |
| Trash, footprints, oil spills dropped by customers | host | Block on replicas; spawn the host's trash |
| Random events (thief, new employee, bus, Denis, sandstorm, cinema, traffic) | host | Block every event roll; receive the event start (call forwarding) and its world changes (spawn sync) |
| Worker delays and moods | host | Suppressed together with the worker AI (worker sync) |
| Minigame layouts (lockpick, belt, taping, shooting range) | the playing machine | Keep local; only the result is sent |
| Idle animations, ambient life, decal looks, sky, screen effects | each machine | Nothing |

## Unblocked sites that must be blocked (bugs today)

Ranked by impact:
1. **Trunk loot on replica cars** (`00_MaskBack_C:RandomAwards`, `BackMask:Award*`, `CollectibleItemsManager:RandomCards`). `RandomAwards` is blocked (2026-12-03), and since 2026-12-04 the host's trunks are written onto replicas and looted through the host (`customers.md`, "Implemented: trunk loot"; untested in game). `RandomCards` turned out to run only inside `RandomAwards`: no client call in `2026-12-03_client-replica-rolls.log`. Confirmed before the block: every client rolls different money, items and cards for every car. Looted money goes through `MoneyDelta` into the shared wallet, so a client can loot money the host's car never had.
2. **Denis graffiti event** (blocked at `Event_Denis_C:OnGameTimeUpdated` since 2026-12-03; the host's decals go through the litter sync, `events.md`) (`Event_Denis_C`, `UDenisTask:FindWallToPaint`, `DenisDecal_C`). A client probably spawns its own graffiti NPC and graffiti that the host never sees, which then gets saved (hypothesis).
3. **Sandstorm and its ruins** (blocked at `Event_Sandstorm_C:OnGameTimeUpdated` since 2026-12-03; the host's storm and ruins are sent, `events.md`) (`Event_Sandstorm_C`, `P_Sandstorm_BP_C:SelectSandPiles`, `RuinSpawner:TrySpawnRuin`). A client starts its own storms and spawns its own rubble (desert map).
4. ~~Customer trash on replicas~~: the client trace shows replicas call `SpawnTrashByCustomer` every frame but drop nothing (0 in 300 s; the host dropped 3 in 355 s). The host's trash and dirt are now sent (`maintenance.md`, "Implemented: trash and dirt").
5. **Broken parts on replica repair cars** (`VehiclePart:TryBroke`). Each client rolls which parts are broken. It matters once clients can repair.
6. **Traffic events** (`UTrafficManagerSubsystem:TryScheduleNextTrafficEvent`, native only). The client's traffic meter shows events that don't drive any spawn (hypothesis). Fixed by mirroring the fields, not by a block.
7. **Employee work delays and moods** (`Employee_*_C`, `FEmployeeStatByLevelStruct`). A joined client runs a copy of every host worker, because it loads the host's save. This is part of worker sync (freezing the client's copies), not a one-line block. The offer roll at load (`RandomEmployees`) is a one-line block (`workers.md`).
8. **Tourist bus** (blocked at `Event_Bus_C:OnGameTimeUpdated` since 2026-12-03) (`Event_Bus_C:SpawnBus`). No bus appears, but the client's `ComingVehicles` diverges (hypothesis).

`Event_PromotionActivateParent_C` also ticks each minute but rolls nothing: the promotion loads a stream level after a set number of days, so it matches once the clock does. It is left running. `Event_Elvis_C` rolls nothing either, but the Elvis it sends shuffles his route (`Array_Shuffle`) and the setting is each player's own, so a client's tick is blocked and the host's Elvis is shown (`events.md`).

DLC schedulers (cinema events, airstrip, junkyard contracts, RV bookings, rental) are (c) until their maps are traced. They probably run on clients too.

## Open questions / next traces

- [x] **Client trace while joined to a host** (`2026-12-03_client-replica-rolls.log`, 300 s, 34 replica cars): replicas run `SpawnTrashByCustomer` and `SpawnDirtyActorByCustomer` every frame but spawned no trash or footprints, and never fired `00_TrashItem_C:OnAiCharacterOverlap`. `RandomAwards` fired on every replica car with nothing under it (blocked). `VehicleStartSetup` runs on replicas.
- [ ] **Repair replica:** no repair car came during the client trace, so `IsRepairQuest` / `TryBroke` never fired there. `IsRepairQuest` is called from the `00_Vehicle_C` ubergraph only for repair cars, and a replica gets its setup type before BeginPlay, so a repair replica almost certainly rolls its own broken parts (hypothesis). Next client trace with a repair customer settles it.
- [x] **Event minute handlers:** `Event_Bus_C`, `Event_Denis_C` and `Event_Sandstorm_C` all roll in `OnGameTimeUpdated`, which clients now block. Still to trace on the host for their spawn sync: `GSSFunctionLibrary:SpawnEvent`, `RuinSpawner:TrySpawnRuin`, `UDenisTask:FindWallToPaint`.
- [x] **Repair customer:** `TryBroke` runs per part after `IsRepairQuest` (`2026-12-02_workshop-restore-upgrade.log` 35.461). Whether replicas also roll it is part of the client trace above.
- [ ] **Traffic events:** scheduled in C++ only, so no trace shows them (none in any trace so far, midnight included). Settle it by eye instead: host and client side by side for a game day with the station traffic meter open; if the meters ever show different events, the field mirror is needed.
- [ ] **Lottery trace:** `LotteryMachine:BuyTicket`, `OnLotteryWin`, `FinishLottery` with parameters. Needs a save with the lottery machine built; the traced saves only show `TakeLotteryTicket_C` tasks that end at once.
- [x] **Price determinism:** buy prices sample a fixed curve at the synced day (`orders.md`), with no random field. Clients only display them; the order sync has the host recompute.
- [x] **Thief:** `StealProducts` removes from `GSSPlayerState.ItemInventory`, the warehouse that `WarehouseShare` polls.
- [ ] **DLC maps:** one trace each on the Airstrip, Drive-in, Junkyard and RV maps to see which schedulers tick on their own.

## Sources

- Bytecode: `research/dumps/build-22000268-full/bytecode/<Class>.txt` for every class named above.
- Headers: `research/dumps/build-22000268-full/CXXHeaderDump/GSS2.hpp`, `GSS2_enums.hpp` (`TRIGGER_RANDOM_NPC_DIALOGUE`, `JOE_RANDOM_CALLS`).
- Traces: hit counts over all of `research/traces/*.log`; hour and midnight timing from `2026-12-01_midnight-day-rollover.log`; trunk rolls from `2026-12-01_trash-pickup-throw_fuel-pump.log` and `2026-12-01_register-checkout-params.log`.
- Code: `mod/GSSCoop/src/game/customers/ClientAuthority.cpp` (`k_rules`), `replicas/CarReplicas.cpp` (setup set before BeginPlay, paint overwritten after).
