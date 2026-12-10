# Machines (ice cream stand, lottery, popcorn)

> **Status:** the lottery machine syncs (see "Implemented: lottery"), untested in game. The rest is mapped from the dumps only. No trace covers any of the three machines yet, and neither the ice cream stand nor the lottery machine was loaded in the dumped world, so their call order and money flow are hypotheses (see "Trace requests for Joel").
> **Sources:** dump build `research/dumps/build-22000268-full` (`CXXHeaderDump`, `UHTHeaderDump/GSS2/Public`, `bytecode/`, `UE4SS_ObjectDump.txt`, the actor CSV); traces only show the lottery relax task ending at once (`2026-12-02_continue-from-menu.log` and others) and `AICharacterBase:UpdatePopcornCooldownTime`; the mod's `CustomerTasks`, `WorkerFreeze`, `CustomerTools`.
> **Needed by:** the "Appliances and machines" card on the Shop list, and the lottery rows in `rng.md`.

## Summary

The card assumed a coffee machine, a hot dog grill and fridges. None of them exists as a class in this build: there are only `TX_CoffeeMachine_01a_*` textures, a grill prop and animations used by the RV BBQ minigame, and the ice cream stand's freezer sounds (`SoundFreezerLoopSmall`, `SoundFreezerLoopBig`).

The interactive machines are:
- **The ice cream stand** (`AIceCreamBuilding`), a building with a scooping minigame. Customers queue at it, and a player or a worker fills their orders.
- **The lottery machine** (`ALotteryMachine`). The player starts a lottery round, customers buy tickets, and the round ends with a payout and a popularity change.
- **The popcorn machine** (`APopcornMachine`). It belongs to the Drive-In Cinema DLC and is only noted here.

Each machine runs on its own: no shared state, no shared manager, and no calls between them. They can be separate sync cards.

Not covered here:
- The packaged ice cream on stand shelves (`IceCream_1_C` .. `IceCream_6_C : AIceCream : AGasStationProduct`, `SmallStandIceCream_lvl1_C` and `BigStandIceCream_lvl1_C` under `00_Stand_C`, customer task `TakeIceCream_C : TakeProduct_Base_C`). That is an ordinary shelf, covered by `shop.md`.
- Food and drink stands, which are plain `AShelf` subclasses (`shop.md`).
- `ASmokeMachine`, a party effect: `OnStartParty`, `CheckIfDancingTime`, `StopWorking`, and a Niagara component. It has no state worth syncing beyond the party itself.
- The BBQ (`RvMinigameInWorld_BBQ`, `UBBQSlotComponent`, `EBBQStage`), an RV camp DLC minigame.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AIceCreamBuilding : AInteractableBuilding` | native | **The ice cream stand.** It runs the minigame state, the current order, the tubs (`Containers`), the cone stacks, the spoon and the bell. Its Blueprint child was not loaded in the dump. It is reached through `AGSSGameState.IceCreamBuilding` (0x0B58) |
| `AIceCreamContainer : AProduct` | native | One tub of one flavour: `Flavour`, `AmountLeft` |
| `AIceCreamCone : AProduct` | native | A cone being built: `Scoops` (`FSoldIceCreamFlavour`: item class string and flavour) |
| `AIceCreamConeContainer`, `AIceCreamHolder`, `ASpoon` | native | Cone stacks, the left and right cone holders, and the spoon |
| `UBuyIceCream : UIteractableActorTask`, `BP_BuyIceCream_C` | native, BP task | The customer's visit: queue, order (`OrderList`, `UpdateCurrentOrder`), wait, VIP progress |
| `GoToIceCreamRelax_C`, `AIceCreamRelaxSpot`, `BP_IceCreamRelaxSpot_C` | BP task, native, BP | The customer sits down after buying. A relax spot is placed in the base level (actor CSV row 1968) |
| `Employee_IceCreams_C : UEmployeeTask` | BP | The worker job (`workers.md`) |
| `ALotteryMachine : AInteractableBuilding`, `LotteryMachine_BP_C` (`/Game/Blueprints/Items/LotteryMachine_BP`) | native, BP | **The lottery.** It holds the state, the preset, the earnings, the timer and the winner name. The BP adds lights, sounds, the win effect and the widgets. It registers itself with `GSSGameInstance:RegisterLotteryMachine` (`UGSSGameInstance.LotteryMachine`, 0x02D8), so there is one per world |
| `Lottery_WBP_C` | BP widget, in the machine's `LotteryWidget` component | The machine's screen. Its buttons choose the preset (left, right), start, cancel, confirm (yes, no) and end. It pays with `GSSPlayerState:SubtractMoney` and calls `SetLotteryParameters`, `CancelLottery` and `FinishLottery` |
| `LotteryPrize_WBP_C` | BP widget | The prize display. It binds `OnLotteryStart`, `OnLotteryWin` and `OnLotteryCancel` |
| `GoToLotteryRelax_C`, `TakeLotteryTicket_C`, `ALotteryMachineRelaxSpot` | BP tasks, native | The customer side: wait near the machine, then queue and buy a ticket (`LotteryMachine:BuyTicket`) |
| `FLotteryPredefinedSettings` (rows of `DT_LotteryMachine`) | struct | One preset: `Prize`, `Price`, `Chance`, `Popularity`, `MoneyMesh` |
| `APopcornMachine : AInteractableBuilding` | native, no BP loaded | Cinema popcorn (see "Popcorn machine") |
| `UDA_CinemaPopcorn`, `ADLCDriveInCinemaManager` | data asset, native | Popcorn money, renown, cooldowns, combo, and refill price |

Enums (`GSS2_enums.hpp`):
- **Ice cream:** `EIceCreamMakingState` (`DEFAULT`, `PLACING_CONE`, `MAKING_SCOOP`, `SELECTING_CONE_TO_PLACE_SCOOP`, `PLACING_SCOOP_ON_CONE`, `CLEANING_SPOON`), `EIceCreamConeSize` (`SMALL`, `MEDIUM`, `BIG`), `EIceCreamFlavours` (10 flavours).
- **Lottery and popcorn:** `eLotteryState` (`READY`, `ACTIVE`, `FINISHED`), `ePopcornMachineState` (`READY`, `INPROGRESS`).
- **Shared enums with machine values:**
  - `ECustomerType::ICE_CREAM` (4)
  - `EEmployeeTask::ICE_CREAM_VENDING` (4); there is no lottery job, and `CINEMA` (6) is DLC
  - `ECharacterState::MINIGAME_ICE_CREAM` (18)
  - `EEconomyDetailedYieldType::ICE_CREAMS` (12), `LOTTERY` (20), `POPCORN` (31)
  - `ERenown_Reasons::ICE_CREAM_CUSTOMERS_SERVED` (4), `LOTTERY` (24)
  - `EItemTypeCategory::IceCream_Containers` (41)
  - `EOrdersType::OrdersIceCream` (2)

## State

**Ice cream stand** (`AIceCreamBuilding`, offsets from `GSS2.hpp`)

| Where (`Class.Field`) | Type | Meaning | Owner | Changes when |
|---|---|---|---|---|
| `AIceCreamBuilding.State` (0x0588) | `EIceCreamMakingState` | Minigame step | The machine whose player is serving | Minigame input |
| `AIceCreamBuilding.OrderList` (0x0AE8) | `TArray<FIceCreamOrders>` | The order being served: cone size and flavours | host | `UpdateOrder`, probably copied from the head customer's `UBuyIceCream.OrderList` *(hypothesis)* |
| `AIceCreamBuilding.IceCreamGivenToCustomer` (0x0AD8) | `TArray<FSoldIceCreams>` | What has been handed over for this order | host | Cone given; checked against `OrderList` (`UI_OnOrderCheck`) |
| `AIceCreamBuilding.Containers` (0x0B00), and on each `AIceCreamContainer` `Flavour` (0x03D0) and `AmountLeft` (0x03B8) | actor array, enum, int32 | **Tub stock** at the stand | host | Each scoop; a new tub loaded (`LoadedContainersInfo`, 0x0A58) |
| `AIceCreamBuilding.PickedUpCone`, `ScoopingContainer`, `Spoon`, `SpawnedScoop`, `LeftHolderIndex`, `RightHolderIndex` | refs, ints | Minigame props | The serving player's machine only | Minigame input |
| `AInteractableActor.GetCurrentUser()` | getter | The customer at the counter (the worker job reads it) | host | Queue moves |
| `AGSSGameState.IceCreamStandInventory` (0x02B0) | `UInventoryComponent*` | Tubs bought but not yet at the stand | host | The ice cream delivery truck unloads (`AIManager_BP_C:SetupDeliveryCars`, `IsIceCreamDeliveryTruck`); orders (`orders.md`) |
| `AGSSGameState.IceCreamBuildingProducts` (0x0580), `IceCreamShop` (0x0450) | `TArray<FProductShopStruct>` | What can be ordered and its prices | host | Shop and price changes (`shop.md`) |
| `AAICharacterBase.IceCreamVendingMoneyModify` (0x0794) | float | A worker's skill multiplier on ice cream money | host | `UpdateSkillStats` (`workers.md`) |

Saved:
- `UGSSSaveGame.SavedIceCreamBuilding` (0x0830, `FSavedIceCreamBuilding`) holds `IceCreamStandLevel`, `bIsOpened`, and `SavedIceCreamContainers` (`Flavour`, `AmountLeft` per tub). It is written by `USaveGamePartyTimeActorComponent:SaveIceCreamBuilding` and read back by `LoadIceCreamBuilding`. Because the Party Time DLC's save component does this, the stand probably comes with that DLC *(hypothesis)*.
- `FGameStateSave.IceCreamStandInventory`, `IceCreamShop`, `IceCreamPreset` and `PreviousOrderIceCreams` hold the stock and the order presets.

**Lottery** (`ALotteryMachine`)

| Where | Type | Meaning | Owner | Changes when |
|---|---|---|---|---|
| `LotteryState` (0x05C8) | `eLotteryState` | Ready, running or finished | host | Start (in `Lottery_WBP_C`), timer end, `FinishLottery`, `CancelLottery` |
| `LotteryPreset` (0x05CC) | int32 | Row of `DT_LotteryMachine` | host | Left and right buttons, `SetLotteryParameters` |
| `CurrentEarnings` (0x05D0) | float | Ticket money taken this round | host | `BuyTicket` *(hypothesis)* |
| `CurrentTimeInSeconds` (0x05D4) | int32 | Time left in the round | host | The machine's timer (`LotteryMachine_BP_C` tick and `K2_SetTimerDelegate`, `UpdateTime`) |
| `CurrentNameIndex` (0x05D8) | int32 | Winner name shown | host | `Lottery_WBP_C:UpdateWinState` (`RandomInteger`) *(hypothesis: the result is stored here)* |
| `HappyAngryMultiplier` (0x05DC) | float | Popularity effect of the round | host | Preset; read by `Lottery_WBP_C` |
| `MachineMapName` (0x05E0) | FName | The sector sublevel the machine is in (`CheckOpenedSection`) | level data | Never |

Saved in `FGameStateSave` as `CurrentLotteryState` (0x0248), `CurrentLotteryPreset`, `CurrentLotteryEarnings`, `CurrentLotteryTime` and `CurrentNameIndex`. After a load, `Lottery_WBP_C:UpdateMachineStateAfterLoad` restores the machine with `SetLotteryParameters(..., bIsUpdateAfterLoad=true)`.

**Popcorn** (`APopcornMachine`): `MachineState` (0x0578), `CurrentCapacity` (0x057C), `MaximumCapacity`, `ProductionTime`, and `ActualProductionTime` (0x05E0). These are saved in `FSavedCinema` (`CurrentPopcornMachineState`, `CurrentPopcornMachineCapacity`, `CurrentPopcornProductionTime`, `PopcornCombo`, `PopcornHighScore`), the Drive-In Cinema block of the save.

## Flow

All of this comes from the call lists in `bytecode/`: no order or arguments are known, and no step has been traced.

### Ice cream stand

**A customer's visit** (`BP_BuyIceCream_C` ubergraph)
1. `IteractableActorTask:FindAndAddAsCustomer` and `InteractableActor:AddToQueue` put the customer in the stand's queue. A queue spot is a `WayPoint`.
2. At the counter, `BuyIceCream:UpdateCurrentOrder` (native) fills `OrderList`, probably with a random order *(hypothesis; the ubergraph's own `RandomIntegerInRange` is listed in `rng.md` as a reaction animation)*. The customer then fires `InteractableBuilding.OnCustomerArrived` (`CustomerArrived__DelegateSignature`) and its action and dialog animations.
3. It waits (`Delay`, `LessEqual_FloatFloat` on a patience value). When it is served, it reports VIP progress (`VIPSubsystem:AddVIPProgress`, or `OnVIPServiceMessedUp`), ends the task (`FinishBeginTask`), and moves on to `GoToIceCreamRelax_C`.

**The player serves** (native; the input handlers are private `BlueprintCallable` functions on the building)
1. Entering the stand calls `SetMinigameActive(true)`. The minigame camera takes over and the character state becomes `MINIGAME_ICE_CREAM` *(hypothesis)*. `UI_OnStartMinigame` and `UI_ShowTutorial` run.
2. `UseBell` rings the next customer (`PlayBellMontage`, then probably `UpdateOrder`). `UI_OnRefreshOrder` shows the order.
3. Making the cone:
   - `PrimaryAction` and `SecondaryAction` take a cone and scoop from a tub (`MoveMouseUpDown`, `MoveMouseLeftRight`, `CanTakeNextScoop`), lowering `AmountLeft`.
   - `PlaceScoopAction` puts the scoop on the cone.
   - `SpoonCleaning` dips the spoon in the water bowl.
   - `ConeRemoving` throws away a wrong cone.
4. Handing the cone over runs `CheckStatusAction` and `UI_OnOrderCheck(bShowInfo, UIOrder)`. When the order matches, the customer's task ends and the stand pays. The payment is native and probably uses `GSSPlayerState:AddMoney` with yield type `ICE_CREAMS` plus `ICE_CREAM_CUSTOMERS_SERVED` renown *(hypothesis)*.
5. `ExitMinigameAction` ends with `SetMinigameActive(false)` and `UI_OnEndMinigame`.

**A worker serves** (`Employee_IceCreams_C` ubergraph; `workers.md` Work step 7)
1. It registers at the stand (`EmployeeTask:FindAndAddAsEmployee`), then finds the customer at the counter (`InteractableActor:GetCurrentUser`) and checks `GSSFunctionLibrary:CanAssistant`.
2. It calls `StartAssistant` on the customer's task, then `IceCreamBuilding:UpdateOrder`.
3. It plays the work montage for `RandomTimeKamil` (`RandomFloatInRange`), shortened by `EmployeeStatByLevelStruct.TimeReduction`.
4. It calls `IceCreamBuilding:FinishOrderEmployee`, which finishes the order natively. That probably pays at `IceCreamVendingMoneyModify` and uses up tub stock *(hypothesis)*.

**Stock.** Tubs are ordered in the PC (`EOrdersType::OrdersIceCream`). They arrive by the ice cream delivery truck into `GSSGameState.IceCreamStandInventory` (`AIManager_BP_C:SetupDeliveryCars`, `WareHouse_C`, `GoToMagazine_C`). From there they reach the stand as `AIceCreamContainer` actors at `ContainersSpawnPoint` *(hypothesis: the stand loads them from that inventory)*.

### Lottery

1. **Load.** `LotteryMachine_BP_C` begin play calls `GSSGameInstance:RegisterLotteryMachine`, builds the widgets and binds the machine's delegates. `Lottery_WBP_C:UpdateMachineStateAfterLoad` restores a saved round, using `GSSGameInstance.OnFinishGameLoaded` and `bIsGameLoading`.
2. **Choosing a preset.** The left and right buttons step `CurrentParametersIndex` through `DT_LotteryMachine` rows (`GetDataTableRowNames`, `GetDataTableRowFromName`). `ChangeLotteryParameters` shows the prize, the price and the popularity effect, and calls `LotteryMachine:SetLotteryParameters`. `UpdateStartButton` enables the start button with `GSSPlayerState:HasEnoughMoney`.
3. **Starting** (the start button, then the yes and no confirm): the ubergraph calls `GSSPlayerState:SubtractMoney`, probably for the prize or a stake *(hypothesis)*. `OnLotteryStart` then fires, `LotteryPrize_WBP_C` shows the prize, and the BP turns its neon on.
4. **Customers.** `GoToLotteryRelax_C` reads `LotteryState`. With no machine, or no running round, it ends at once: the traces show `FinishBeginTask(TaskState=TaskIgnore)`. `TakeLotteryTicket_C` queues (`AddToQueue`), plays the ticket montage, calls `LotteryMachine:BuyTicket` (native, called from bytecode), then waits for `OnLotteryFinish` or `IgnoreTaskOnCancelLottery` (`OnLotteryCancel`). `BuyTicket` probably adds `Price` to `CurrentEarnings` and rolls `Chance` *(hypothesis; `rng.md`)*.
5. **End.** The timer counts `CurrentTimeInSeconds` down. Then, or when the end button is pressed, `Lottery_WBP_C` calls `LotteryMachine:FinishLottery`. On a win, `OnLotteryWin` triggers `LotteryMachine_BP_C:LotteryWin` (the `NS_Lottery_Win` effect, `SFX_Male` or `SFX_Female`) and `Lottery_WBP_C:UpdateWinState` picks a winner name with `RandomInteger`. `UpdateSummaryValue` and `UpdateEarnings` show the totals. The payout of `CurrentEarnings` (yield `LOTTERY`) and the popularity change (`ERenown_Reasons::LOTTERY`, `HappyAngryMultiplier`) are native, inside `FinishLottery` *(hypothesis)*.
6. **Cancel.** The cancel button calls `LotteryMachine:CancelLottery`, which fires `OnLotteryCancel`. Whether the money comes back is unknown.

### Popcorn machine (Drive-In Cinema DLC)

These classes were not loaded in the dump; the names are from the headers only.
- **Production:** `StartProduction`, `UpdateProductionTime`, `SetMachineState` and `CheckForEmptyMachine` run the machine, with the delegates `OnTimeUpdate`, `OnCapacityUpdate`, `OnPopcornGenerated`, `OnStateChanged` and `OnEmptyMachine`. `CheckForPopcornSpawn` is a Blueprint event.
- **Delivery:** the player throws popcorn boxes into cinema cars (`EGameActivityType::POPCORN_THROWING`), and `PopcornDeliveredActions(PopcornBox, Vehicle)` pays out. The amount comes from `UDA_CinemaPopcorn.PopcornMoney` with the manager's combo bonus (`GetPopcornMoneyBonus`).
- **Manager and customers:** `ADLCDriveInCinemaManager` keeps `PopcornBoxes`, `CurrentPopcornCombo`, `CurrentPopcornHighScore` and `OnPopcornRefilled(RefillPrice)`. Customer cooldowns are on `AAICharacterBase` (`CinemaPopcornCooldownTime`, `StartPopcornCooldown`, `UpdatePopcornCooldownTime`).
- **Scope:** this belongs to a cinema research card rather than this one.

## Who uses what

| Machine | Player | Customer | Worker |
|---|---|---|---|
| Ice cream stand | Minigame at the counter | `BP_BuyIceCream_C`, then `GoToIceCreamRelax_C` | `Employee_IceCreams_C` |
| Lottery | Configures, starts, cancels and ends rounds on the machine's screen | `GoToLotteryRelax_C`, `TakeLotteryTicket_C` | None |
| Popcorn | Produces and throws boxes | Cinema customers in cars | `EEmployeeTask::CINEMA` (DLC) |

## What the mod does today

The lottery machine syncs (see "Implemented: lottery"). For the others, what reaches the machines comes from other systems:
- **Customers.** Ice cream and lottery customers spawn on the host and show on clients as replicas. Their tasks run only on the host. `core/sync/CustomerTasks` maps `GoToLotteryRelax_C` and `GoToIceCreamRelax_C` to "waiting". `BP_BuyIceCream_C` logs as "other", and `TakeLotteryTicket_C` logs as "shopping" through the `Take*` rule. Both are log labels only.
- **Workers.** A client's copy of the ice cream worker is frozen (`WorkerFreeze` blocks `Employee_IceCreams_C:ExecuteUbergraph_Employee_IceCreams`). The host's worker serves on the host, and its money reaches the client through `MoneyState`.
- **Money.** The wallet watcher on each machine catches any payout, ticket, prize or stake. A client's change goes to the host as `MoneyDelta`.
- **Host tools.** `cust:icecream` spawns an ice cream customer (`ECustomerType` 4), and the products tab has an ice cream category.

What this means on a joined client today *(hypothesis until traced)*:
- **Ice cream stand.** The client's stand has no real customer: replicas run no `BP_BuyIceCream_C`, so the order list stays empty. A client player entering the minigame has nothing to serve, or serves stale state from the save. Tub stock (`AmountLeft`) changes on each machine separately. Two players can be in the minigame at once.
- **Lottery machine.** Before `LotteryShare`, the client's machine resumed the saved round and ran its own timer, a client's start took its stake without starting the host's round, and a client's end could pay a second time.

## Implemented: lottery

`game/shop/LotteryShare`, `LotteryMachine` and `core/sync/LotterySync`, gated by `ShareCustomers` (tickets come from the host's customers). Protocol 33: `LotteryScreen` (226) and action 150 (LotteryPress).

The design treats the machine's screen as one shared screen, because the dumps don't show which button pays or which one the yes and no confirm:
- **Client presses.** All seven `Lottery_WBP_C` button handlers are blocked on a client and sent as action 150 with the button's index. The host checks the same button is enabled on its own screen and runs the same handler there, so the game's own checks, `SubtractMoney`, `SetLotteryParameters`, `CancelLottery` and `FinishLottery` run once, in the host's game. The host logs the machine before and after each replayed press.
- **Host screen.** Every 0.25 s the host reads its machine's six fields and its screen's page (`WidgetSwitcher_0.ActiveWidgetIndex`) and preset choice (`CurrentParametersIndex`), and broadcasts `LotteryScreen` when any changed, and to joiners.
- **Client screen.** Every 0.25 s the client writes the host's values into its own machine, so its own timer can't drift. A running round never shows less than 1 second there, so nothing on the client sees its timer end. When the round's state changes it runs the load path (`UpdateMachineStateAfterLoad`, `LotteryPrize_WBP_C:UpdatePrizeStateAfterLoad`) and `LightOn` or `LightOff`. Then it sets the page, runs `ChangeLotteryParameters` for a new choice while ready, and `UpdateTime`, `UpdateEarnings` and `UpdateSummaryValue` for those changes. The fields are written again after the redraw, which may call `SetLotteryParameters` itself.
- **Host tools.** `lottery:unlock` buys the section named by the machine's `MachineMapName`, or the first unlockable map with "lottery" in its name (the map list goes to UE4SS.log if none). `lottery:ticket` calls `BuyTicket` on a running round, and `lottery:end` sets the timer to 5 seconds.

Unknowns the first test answers:
- Whether a replayed handler works with the host player away from the machine. The ubergraph reads `WidgetInteractionComponent:GetHoveredWidgetComponent`; if a handler checks it, the host's log shows the press with no change.
- Whether `UpdateMachineStateAfterLoad` on a client starts anything (a notification, the round's sound) beyond the redraw.
- Whether the timer ends a round by itself on the host or waits for the end button.

## Hook points

Blockable means a Blueprint function, or a native reached through `ProcessEvent`. A native called straight from bytecode can only be observed (ADR 0002).

| Function | Kind | Pre/Post | Use |
|---|---|---|---|
| `IceCreamBuilding:SetMinigameActive` | native, probably reached through the interaction code *(hypothesis)* | pre (both) | Lock: allow one player at a time, as `StationLocks` does for the register. If the hook doesn't see it, poll `State` instead |
| `IceCreamBuilding:UseBell`, `PrimaryAction`, `PlaceScoopAction`, `ConeRemoving`, `SpoonCleaning`, `ExitMinigameAction` | native, bound to input *(hypothesis: dynamic bindings, so `ProcessEvent`)* | observe | The trace shows which ones fire and in what order |
| `IceCreamBuilding:UI_OnOrderCheck` | BP event (`BlueprintImplementableEvent`) | post (host) | Order check result. On a client serving a host customer, this is where to send the result |
| `IceCreamBuilding:UpdateOrder`, `FinishOrderEmployee` | native, from `Employee_IceCreams_C` bytecode | observe (host) | Worker serving. Already stopped on clients by freezing the job |
| `BuyIceCream:UpdateCurrentOrder` | native, from bytecode | observe (host) | Order rolled. Host only, because only the host runs customer AI |
| `BP_BuyIceCream_C:ExecuteUbergraph_BP_BuyIceCream` | BP | none | Host AI. It doesn't run on replicas |
| `Lottery_WBP_C:BndEvt__Lottery_WBP_StartButton_K2Node_ComponentBoundEvent_2_OnButtonClickedEvent__DelegateSignature`, `..._YesButton_K2Node_ComponentBoundEvent_4_...`, `..._NoButton_K2Node_ComponentBoundEvent_5_...` | BP, blockable | block (client) | Start a round: send an action. The host replays the same handler on its own widget |
| `Lottery_WBP_C:BndEvt__Lottery_WBP_LeftButton_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature`, `..._RightButton_K2Node_ComponentBoundEvent_1_...` | BP, blockable | block (client) | Preset choice: send an action |
| `Lottery_WBP_C:BndEvt__Lottery_WBP_CancelButton_K2Node_ComponentBoundEvent_3_OnButtonClickedEvent__DelegateSignature`, `..._EndButton_K2Node_ComponentBoundEvent_6_...` | BP, blockable | block (client) | Cancel and end: send an action. This stops the client's own `FinishLottery` payout |
| `LotteryMachine:SetLotteryParameters`, `FinishLottery`, `CancelLottery` | native, from `Lottery_WBP_C` bytecode | observe (host) | Not blockable. Block their widget callers instead |
| `LotteryMachine:BuyTicket` | native, from `TakeLotteryTicket_C` bytecode | observe (host) | Ticket sold (`rng.md` already lists the post hook) |
| `Lottery_WBP_C:UpdateWinState` | BP | block (client) | Winner name roll. The client shows the host's `CurrentNameIndex` *(hypothesis: that's where it is stored)* |
| `Lottery_WBP_C:UpdateMachineStateAfterLoad`, `UpdateEarnings`, `UpdateTime` | BP | call (client) | Possible redraw after the field mirror writes the machine's fields |
| `PopcornMachine:StartProduction`, `SetMachineState`, `PopcornDeliveredActions` | native | later | Cinema card |

## Randomness

Listed in `rng.md`: `ALotteryMachine:BuyTicket` (`Chance`), `Lottery_WBP_C:UpdateWinState`, `Employee_IceCreams_C` (`RandomTimeKamil`), the `BP_BuyIceCream_C` reaction roll and `UBuyIceCream:UpdateCurrentOrder`, which probably rolls the cone size and flavours in host AI.
- **Popcorn:** the starting delay and cooldowns are `FFloatRange` values in `UDA_CinemaPopcorn` (native, cinema card).

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Ice cream order contents, queue, patience | host (customer AI) | Show replicas (shipped) |
| Who stands at the stand | host lock, first claim wins | Ask before entering; refused while someone else serves |
| Serving a host customer from a client | host finishes the task and pays | The client runs the minigame on a staged copy of the host's order and sends the cones it handed over, as `CheckoutClient` does for the register. Until that exists, the stand is closed to clients with a message |
| Tub stock (`AmountLeft` per tub, which tubs are loaded) | host | Apply the host's per-tub amounts. The scoops the client takes while serving are sent with its result |
| Stand stock and deliveries (`IceCreamStandInventory`) | host | The orders and deliveries modules (`orders.md`); not done yet for ice cream |
| Stand level and opened flag | host | `building.md` |
| Ice cream worker | host | Frozen copy (shipped); poses come from `WorkerShare` |
| Lottery preset, start, cancel, end | host | Block the widget buttons; send an action; the host replays the handler on its own widget, so its own checks and `SubtractMoney` run once |
| Lottery state, earnings, time, winner | host | Field mirror (below). The client's own timer may still count but is overwritten |
| Tickets and wins | host (customer AI, RNG) | Nothing to do |
| Lottery and ice cream money, popularity | host | `MoneyState` and the popularity mirror (shipped) |
| Popcorn | host | Cinema card |

## Generic pieces

- **Field mirror (covers):**
  - The lottery machine was planned here, but the screen's page and choice live on the widget and its switcher, and the redraw depends on what changed, so `LotteryShare` sends them in its own message instead.
  - `IceCreamBuilding.OrderList` as `Target::Singleton` would show the host's current order on a client's stand screen. That is only useful once clients can serve.
- **Field mirror (doesn't cover):** `AIceCreamContainer.AmountLeft`. The tubs are runtime-spawned actors with no stable path, so they need entity ids or a per-flavour list sent by a module.
- **Call forwarding:** `LotteryMachine:SetLotteryParameters` takes a struct (`FLotteryPredefinedSettings`, with a `UStaticMesh*` asset reference that imports) and is called from bytecode, so a hook may not see it. The field mirror is simpler.
- **Custom modules:**
  - `LotteryShare` (built): one action for every button, and the `LotteryScreen` message.
  - `IceCreamShare`: lock, tub amounts, and later client serving.

## Sync design (draft)

| Message | Dir | Channel | Fields |
|---|---|---|---|
| `LotteryScreen` (built) | host to all | reliable | The machine's six fields, the screen's page and choice (`docs/protocol.md`) |
| Action 150 LotteryPress (built) | client to host | reliable | `u8 button`. The host replays that button's handler on its own `Lottery_WBP_C` |
| `LockClaim` / `LockRelease` (existing) | both | reliable | The ice cream stand as a fourth station kind |
| IceCreamStock | host to all | reliable, on change | Per tub: `u8 slot`, `u8 flavour`, `i32 amountLeft` |
| Ice cream serve (later) | both | reliable | Like `CheckoutBasket` and `CheckoutResult`: the host sends the customer id and `OrderList`; the client sends the cones (size and flavours) and the tubs it scooped from |

## Open questions / next traces

- [ ] **Is the ice cream stand Party Time DLC content?** *(hypothesis: yes, its save block is in `USaveGamePartyTimeActorComponent`)* This decides whether Joel can test it at all. Check his DLC list, or whether the Host tools building unlock can open it.
- [ ] **Which ice cream minigame functions go through `ProcessEvent`**, and the order of bell, order, scoop, hand-over and pay. See Trace A.
- [ ] **How the stand is paid and where stock goes down** (player path and `FinishOrderEmployee`). See Trace A.
- [ ] **How tubs reach the stand from `IceCreamStandInventory`.** See Trace A.
- [ ] **Lottery money:** what `SubtractMoney` at the start takes, whether `FinishLottery` pays `CurrentEarnings`, what a win and a cancel cost, and whether the timer ends the round by itself. See Trace B.
- [ ] **Where the winner name is stored** (`CurrentNameIndex` or a widget variable). See Trace B.
- [ ] **Does a joined client's lottery machine pay out on its own?** See Trace C.
- [ ] **Popcorn:** only if the Drive-In Cinema DLC is owned. Defer to a cinema card.

### Trace requests for Joel

All of these are single player unless stated. GSSTracer reads its INI once at start, so edit `[Params] Functions` before launching. Note the in-game clock when you start, and say what you did at what time.

**Trace A: ice cream stand** (`research/traces/YYYY-MM-DD_icecream-stand.log`)
1. Load a save with the ice cream stand built and open, and with tubs at the stand. If you don't have it, try the Host tools building unlock first and say whether the stand appears. Note the wallet.
2. F2 to start. Spawn one ice cream customer (Host tools, "Ice cream customer").
3. Walk to the stand and enter it. Ring the bell, make the order correctly and hand it over. Note the wallet.
4. Spawn a second customer. Make one wrong scoop, throw the cone away, clean the spoon, then make it right. Exit the minigame.
5. Put a worker on Ice cream (if you have one) and let it serve one more customer. Note the wallet.
6. F2 to stop.
- `[Params] Functions`: `:SetMinigameActive;:UseBell;:UpdateOrder;:UpdateCurrentOrder;:PrimaryAction;:SecondaryAction;:PlaceScoopAction;:ConeRemoving;:SpoonCleaning;:CheckStatusAction;:ExitMinigameAction;:UI_OnOrderCheck;:FinishOrderEmployee;:StartAssistant;:AddMoney;:SubtractMoney;:AddValue;:UpdateHappyAngry;:FinishBeginTask`
- Answers: the call order, which input functions are visible, where the money and renown are paid, how stock goes down, and the order format.

**Trace B: lottery round** (`research/traces/YYYY-MM-DD_lottery-round.log`)
1. Load a save with the lottery machine's sector bought. Note the wallet.
2. F2 to start. At the machine, press right twice and left once, then start, and confirm with yes. Note the wallet.
3. Stand by and let customers buy tickets until the timer runs out. Don't press anything until then, and note whether the round ends by itself.
4. Press end, if it is still needed. Note the wallet and the winner name.
5. Start a second round and cancel it after one ticket. Note the wallet.
6. Start a third round, F5 halfway through, F9, and let it finish. F2 to stop.
- `[Params] Functions`: `:SetLotteryParameters;:BuyTicket;:FinishLottery;:CancelLottery;:CreateNotification;:UpdateWinState;:LotteryWin;:UpdateMachineStateAfterLoad;:UpdateEarnings;:AddMoney;:SubtractMoney;:UpdateHappyAngry;:RegisterLotteryMachine`
- Answers: the cost of starting, the payout, what a win and a cancel do, whether the timer ends the round on its own, and how a load restores it.

**Trace C: lottery on a joined client** (two instances; `research/traces/YYYY-MM-DD_client-lottery.log` from the client, plus both GSSCoop logs)
1. Start a round on the host and let a few tickets sell. Then the client joins.
2. The client walks to the machine and looks at the screen. Note the time and earnings shown on both machines.
3. When the round ends on the host, the client presses end first, then the host. Note both wallets after each press.
- Same `[Params] Functions` as Trace B, on both.
- Answers: whether the client's machine runs its own timer and pays its own earnings (the double payout above).

## Sources

- **Headers** (`research/dumps/build-22000268-full/CXXHeaderDump/`):
  - `GSS2.hpp`: `AIceCreamBuilding`, `AIceCreamContainer`, `AIceCreamCone`, `ASpoon`, `UBuyIceCream`, `ALotteryMachine`, `APopcornMachine`, `UDA_CinemaPopcorn`, `ADLCDriveInCinemaManager`, `AAICharacterBase`, `AGSSGameState`, `UGSSGameInstance`, `UGSSSaveGame`, `FGameStateSave`, `FSavedIceCreamBuilding`, `FSavedIceCreamContainer`, `FSavedCinema`, `FIceCreamOrders`, `FSoldIceCreams`, `FLotteryPredefinedSettings`, `USaveGamePartyTimeActorComponent`
  - `GSS2_enums.hpp`: the enums listed under Classes
- **UHT** (`UHTHeaderDump/GSS2/Public/`): `IceCreamBuilding.h`, `PopcornMachine.h`, `LotteryMachine.h`, `SmokeMachine.h`, `BuyIceCream.h`, `DA_CinemaPopcorn.h`
- **Bytecode** (`bytecode/`):
  - Ice cream: `BP_BuyIceCream_C`, `GoToIceCreamRelax_C`, `TakeIceCream_C`, `Employee_IceCreams_C`, `IceCream_1_C`, `SmallStandIceCream_lvl1_C`, `BigStandIceCream_lvl1_C`
  - Lottery: `LotteryMachine_BP_C`, `Lottery_WBP_C`, `LotteryPrize_WBP_C`, `TakeLotteryTicket_C`, `GoToLotteryRelax_C`
  - Other: `AIManager_BP_C`, `WareHouse_C`, `GoToMagazine_C`, `GoToCinema_C`, `WBP_TestUpgradeTree_2_0_DemoMapka_C`
- **Object dump and actor CSV:** which classes were loaded, the relax spots, and the coffee machine textures
- **Mod:** `mod/GSSCoop/src/core/sync/CustomerTasks.cpp`, `game/customers/WorkerFreeze.cpp`, `game/tools/CustomerTools.cpp`, `game/shop/StationLocks.cpp`
- **Related docs:** `workers.md`, `customers.md`, `money.md`, `rng.md`, `building.md`, `shop.md`, `orders.md`, `save.md`
