# Money & economy

> **Status:** syncing (the shared wallet ships: protocol 3, `game/economy/MoneyShare`). Station stats sync through `StatsShare` (`stats.md`); the PC economy charts are the host's on every machine and count what clients earn and spend (`ChartShare`, `ChartForwarding`, `stats.md`); the prologue loan's credits and timer follow the host (`game/economy/LoanShare`, "Credits and the prologue loan"); loans from the PC's bank tab are taken by the host for any player and their deadline follows the host (`game/economy/BankLoanShare`, "Bank loans"); the loan biker's scene plays for every player while only the host's takes the money (`game/economy/LoanBikerShare`, "Bank loans"); contract points don't sync yet; popularity follows the host through the field mirror. The doubled wallet on join is found and fixed (the session started before the save finished loading). Trace-pending: wages, trunk loot on replica cars, two players spending at once, quest side effects of the mod's own `AddMoney`.
> **Sources:** `research/traces/2026-12-01_fuel-up-with-payment.log`, `2026-12-01_register-checkout.log`, `2026-12-01_register-checkout-params.log`, `2026-12-01_customer-visit-angry.log`, `2026-12-01_pc-order-and-delivery.log`, `research/probe/2026-12-01_reads_probe-*.log`, dump build `research/dumps/build-22000268-full` (headers and Blueprint bytecode). Builds on the money findings in `fuel.md`, `shop.md`, `orders.md`, `customers.md`, `workers.md`, `building.md` and `quests.md`.
> **Needed by:** "Client wallet showed double the host's after joining", the popularity and station stats cards, wages (`workers.md`), loans.

## Summary

Covers the wallet (the money the player spends), every way money comes in or goes out, the station statistics (register, fuel, garage totals, daily economy charts) and popularity (happy/angry), which is paid out in the same call as money.
In co-op every player must see one balance and every sale must be paid exactly once. The engine has no shared wallet, though: **money lives on each player's own `AGSSPlayerState`**. So co-op needs one host-owned wallet that clients only mirror.

Key findings:
- **All customer income goes through one BP function:** `AIHumanBase_BP_C:OnFinishedTask`, then `Task Result(TaskClass, RenownReason, TaskResult, money, Instigator)`, then `GSSFunctionLibrary:GetGSSPlayerState` and `GSSPlayerState:AddMoney`. Then come the stats (`AddFuelMoney`, `AddCashMoney` or `AddGarageMoney`, `StatKeeper:AddValue`), a VIP bonus check and popularity (`UpdateHappyAngry`). Fuel and the register both pay this way.
- **Spending happens inside native code.** `PC_OrderList:TryOrderProducts` lowers the balance with no `SubtractMoney` UFunction call in the trace; only the HUD reacts. **So a UFunction hook on `AddMoney` / `SubtractMoney` doesn't see every change**, which is why `MoneyShare` polls.
- **Most Blueprint purchases pay with `AddMoney`, not `SubtractMoney`** (tech tree, warehouse and workshop upgrades, decorations; `building.md`), probably with a negative amount *(hypothesis)*. The wallet watcher catches both.
- **The save holds the wallet twice:** `FPlayerSave.TotalMoney` and `FPlayerSave.SavedInventory.money` (the inventory component the wallet lives in). Which one the load applies, and how, is unknown (see the doubled wallet below).

## Classes

| Class | Kind | Role |
|---|---|---|
| `AGSSPlayerState`, `GSSPlayerState_BP_C` | native, BP (BeginPlay only) | **The wallet.** `AddMoney(DetailedYieldType, Quantity, money, bTrackEconomy, MoneyType, ForcedYieldType)`, `SubtractMoney(DetailedYieldType, Quantity, money, bTrackEconomy, MoneyType)`, `GetMoney`, `HasEnoughMoney`, `PayLoan`, `AddCredits` / `GetCredits`, `AddContractPoints`. Delegates `OnCharacterMoneyDelegate(CharacterMoney, Difference, YieldType)`, `OnCharacterCreditsDelegate`, `OnContractPointsUpdated`. The balance is `ItemInventory.money` |
| `UGSSFunctionLibrary` | native | `GetGSSPlayerState(WorldContext)` (no player index, so the local player's state *(hypothesis)*), `HasEnoughMoney(PC, RequiredMoney)`, `CanBePaid` / `CanBePaid_Tag` (purchase checks), `GetStatKeeper`, `GetEconomyTracker` |
| `AIHumanBase_BP_C` | BP | Customer. `OnFinishedTask` then `Task Result` **pays out** (see Flow) |
| `AGSSGameState`, `GSSGameState_BP_AiManger_C` | native, BP | Station stats: `AddCashMoney`, `AddFuelMoney`, `AddGarageMoney`; popularity `UpdateHappyAngry(Count, Instaginator, SourceOfRenown, HappyReason)`. Prices: `GetProductBuyPrice(Curve, DayOffset)`, `GetProductSellPrice(ProductName, bSingle)`, `GetFuelBuyPrice(Type, DayOffset)`, `GetFuelSellPrice` |
| `UEconomyTrackingSubsystem` | native world subsystem | Economy charts on the PC: `TotalMoneyEarned` / `TotalMoneySpent`, `AddNewDailyEconomyInfo(Value, Amount, YieldType, ...)`, `AddNewDailyEconomyInfoOrder`, `RecievePassiveIncome`, `SaveEconomyData`. Fed by `AddNewDailyEconomyInfo`, called from C++ only: by `AddMoney` when `bTrackEconomy` is set, and by the register and pump finishes, PC orders and some DLC code (`stats.md` "Native findings"). A register sale's `Task Result` passes `bTrackEconomy = False`; its chart entry comes from `FinishCashGame` |
| `UEconomyTracker` | native component | Per-product stats: `ProductSold`, `ProductBought`, `FuelSold`, `FuelBought`. Never seen in a trace (called natively, *hypothesis*) |
| `UStatKeeper` | native component | Lifetime stats (`Stats: TArray<FGSSStatHolder>`), `AddValue`, delegate `OnGSSStatUpdated`. Feeds quests and achievements |
| `UInventoryComponent` | native | `money` (0x134), `AddMoneyInventory(NewMoney)`, `OnMoneyStatuedUpdated(LeftMoney)`. Holds the wallet on the player state and trunk loot money on vehicles |
| `ABackMask`, `00_MaskBack_C` | native, BP | Car trunk. `AwardMoney(ChanceToGet, MinMoney, MaxMoney, out Money)` rolls loot money when a car spawns (RNG; `customers.md`); looting pays it into the wallet (Flow) |
| `UTrafficManagerSubsystem` | native | Fuel sell price (`SetFuelSellPrice`; `fuel.md`) |
| `UPC_OrderList` | native widget | `TryOrderProducts`: the money check and payment for orders, all native (`orders.md`) |
| `UPC_BankTab`, `PC_Bank_WBP_C`, `ULoansDataAsset` (`/Game/Economy/Loans_DA`), `FLoan{LoanAmount, PayOffAmount, TimeToPayBack, VolcanoAngerIncrease}` | native, BP | Loans: `RequestLoan`, `PickLoan`, `PayLoan`, called only from the bank tab Blueprint `PC_Bank_WBP_C`. What the natives do is read from the game's exe ("Bank loans") |
| `Event_LoanPrologueEnd_C`, `WBP_LoanEvent_C` | BP | The uncle's loan deadline after quest 29 and its HUD timer ("Credits and the prologue loan") |
| `Event_LoanEnd_C`, `DE_LoanBiker_C` | BP | A loan deadline class nothing uses (the bank tab's `EventClass` is `Event_LoanPrologueEnd_C`), and what happens when a loan runs out ("Bank loans") |
| `UEmployeeShift` (`bAutopay`, `TryToPaySalary`), `UGSSFunctionLibrary:GetWorkCostPerHourClass` | native | Employee wages (`SALARIES` yield type). Native with no Blueprint caller (`workers.md`) |
| `UAddMoneyGameAction` (`MoneyToAdd`) via `UActionManagerSubsystem:HandleAction(GameAction, Instigator)` | native | Money from game actions in data: objective `StartActions` / `FinishActions` (`quests.md`) and upgrade actions (`building.md`). No Blueprint calls `HandleAction` |
| `UMoneyTransferEvent`, `Event_MoneyTransfer_C` (`Amount`, `FromLevelName`, `TargetLevelName`) | native, BP | Money moved between maps (DLC maps); pays with `AddMoney`, ticks on game minutes. Out of scope for now |
| `VIPSubsystem` | native | `IsVIPBonusActive`, checked in every `Task Result` |
| `Money_Widget_WBP_C`, `WBPHud_Money_Anim_C`, `NPC_MONEY_WIDGET_C`, `Happy_Widget_C`, `WBP_Hud_Popularity_Anim_C` | BP widgets | HUD balance (`MoneyUpdate`, bound to `OnCharacterMoneyDelegate` of the controller's `PlayerState`; `PlayPlusAnimation` / `PlayMinusAnimation`), the floating "+$" over a customer, the popularity bar |
| Enums (`GSS2_enums.hpp`) | | `EEconomyDetailedYieldType` (36 values plus `MAX`: `PRODUCTS`, `GAS`, `SALARIES`, `LOAN`, `TIPS`, `DELIVERY`, ..., `NOT_RELEVANT` = 35), `EEconomyGeneralYieldType` (`REVENUE`, `COST`, `NOT_RELEVANT` = 2), `EMoneyType` (`Normal`, `Fuel`, `Cash`, `Garage`) |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AGSSPlayerState.ItemInventory` (0x320) `.money` (0x134) | float | **The wallet.** One per player state, so each machine has its own. The same component also holds the warehouse stock (`shop.md`) | `AddMoney`, `SubtractMoney`, native purchases (`TryOrderProducts`), save load |
| `AGSSPlayerState.ContractPoints` (0x32C) | float | Secondary currency (DLC features *(hypothesis)*) | `AddContractPoints` (tech tree `PayCost`) |
| `AGSSPlayerState` credits (not reflected; the float at 0x360, read from the exe's `GetCredits`) | float | **Loan balance**, negative while owed. Only `GetCredits` / `AddCredits` / `PayLoan` reach it | `AddCredits` (quests 29 and 32, `RequestLoan`, the loan biker), `PayLoan`, save load |
| `AGSSPlayerState.LastLoanVolcanoAngerIncrease` (0x328) | int32 | The taken loan's `VolcanoAngerIncrease`; only the loan biker's DLC 7 widget reads it | `RequestLoan` |
| save `FPlayerSave.TotalMoney` (+0x18), `SavedInventory.money` (+0x28 +0x20), `Credits`, `ContractPoints` | float | **Saved wallet**, one player per save (`save.md`) | game save |
| `AGSSGameState.CashMoney` (0xA44), `FuelEarnedMoney` (0xA48), `FuelSpendMoney` (0xA4C), `GarageMoney` (0xA50) | float | Station totals per income kind (also in `FGameStateSave`) | `AddCashMoney`, `AddFuelMoney`, `AddGarageMoney` |
| `URenownPopularity.RenownProgress` (0x60), `RenownLevel` (0x78) | int32 | Popularity, on `URenownSubsystem.RenownPopularity`. `AGSSGameState.HappyAmount` / `PopularityLevel` stay 0 and 1 at runtime (legacy) | `UpdateHappyAngry`, then `OnHappyAngryUpdated`, `OnHappyAngryPopularityLevelUp` |
| `UEconomyTrackingSubsystem.TotalMoneyEarned` / `TotalMoneySpent`, daily economy info | float, unreflected map | PC economy charts, keyed by day and yield type | `AddNewDailyEconomyInfo` (native); synced by `ChartShare` and `ChartForwarding` (`stats.md`) |
| `UStatKeeper.Stats` | `TArray<FGSSStatHolder>` | Lifetime stats for quests and achievements | `AddValue` |
| `UInventoryComponent.money` on vehicles (`ABackMask.ItemInventory`) | float | Loot money waiting in a car trunk | `AwardMoney`, then `AddMoneyInventory` at car spawn; emptied on loot |
| `UTrafficManagerSubsystem.FuelSellPrices` | array | Fuel price (`fuel.md`) | `SetFuelSellPrice` |
| Product buy and sell prices | derived | `GetProductBuyPrice(Curve, DayOffset)` reads a curve at the current day. Product sell prices have no setter in this build: only fuel has a player-set price | the day number changes (`time.md`) |

## Flow

### Income: a customer task ends (fuel, register)

From `fuel-up-with-payment.log` (6.901) and `register-checkout.log` (21.534, 41.885, 59.319). The trigger differs (fuel: `AFuelStation:FinishFuelMiniGame`; register: `CashShop_BP_C:UI_EndOfMinigameNotification`), but the payout is the same:

1. `AIHumanBase_BP_C:OnFinishedTask(TaskClass, RenownReason, TaskResult, TotalMoney, Instigator)` (S), then `Task Result` (S), then `GSSFunctionLibrary:LoadTaskIfNeeded` x3.
2. `GSSFunctionLibrary:GetGSSPlayerState` (N), then **`GSSPlayerState:AddMoney`** (N), which fires `Money_Widget_WBP_C:MoneyUpdate` and `WBPHud_Money_Anim_C:PlayPlusAnimation`, and `QuestChallengeManager:StatUpdated`.
3. `VIPSubsystem:GetCurrentMapDLC` / `IsVIPBonusActive`, then `NPC_MONEY_WIDGET_C:Construct` / `SetReasonImage` (the floating "+$").
4. A second `VIPSubsystem:IsVIPBonusActive`, then the station stat: **`GSSGameState:AddFuelMoney`** (fuel) or **`GSSGameState:AddCashMoney`** (register); `StatKeeper:AddValue` on success.
5. **`GSSGameState:UpdateHappyAngry`**, then `QuestChallengeManager:StatUpdated`, `Happy_Widget_C:OnHappyAngryUpdated` and `WBP_Hud_Popularity_Anim_C:PlayPlusAnimation` or `PlayMinusAnimation`, `TestScalingWidget_C:UpdateHappy` per customer in view.

Everything happens in one frame. `Task Result`'s call list (bytecode) also has `AICharacterBase:GetMoneyModifyPerSkill`, `GetSkillParams`, `EmployeeSkill.MoneyMultiply` and `EmployeeStatByLevelStruct.ExtraMoneyMultipler`: the payout is scaled when an employee served the customer *(hypothesis)*. It has `NotEqual_FloatFloat` and byte compares, which fits `AddMoney` being skipped when `money` is 0 (the abandoned checkout below).

Argument values for one register sale (`register-checkout-params.log`, 15.932, VIP bonus inactive):

| Call | Arguments |
|---|---|
| `Task Result` | `TaskClass=GoToCash_C`, `RenownReason=SHOP_CUSTOMER_SERVED`, `TaskResult=TaskSuccess`, `money=12.32`, `Instaginator=None` |
| `GSSPlayerState:AddMoney` | `DetailedYieldType=PRODUCTS`, `Quantity=1`, `money=12.32`, `bTrackEconomy=False`, `MoneyType=Normal`, `ForcedYieldType=NOT_RELEVANT` |
| `GSSGameState:AddCashMoney` | `Count=12.32` |
| `GSSGameState:UpdateHappyAngry` | `Count=1`, `Instaginator=<the customer>`, `SourceOfRenown=SHOP_CUSTOMER_SERVED`, `HappyReason=None` |

So with no employee the amount passes through unchanged. A served customer is worth +1 popularity. (`Instaginator` is the game's own spelling.)

### Abandoned checkout (no money)

From `customer-visit-angry.log` (105.054): `CashShop:CancelMinigame`, `UI_EndOfMinigameNotification`, `OnFinishedTask`, `Task Result`, `LoadTaskIfNeeded` x3, `IsVIPBonusActive`, **`AddCashMoney`**, **`UpdateHappyAngry`** (minus). **No `GetGSSPlayerState` or `AddMoney`.** `AddCashMoney` still runs, probably with 0 *(hypothesis)*.

### Spending: PC product order

From `pc-order-and-delivery.log` (see `orders.md`):
1. (0.301) Opening the PC: `Money_Widget_WBP_C:Construct`, `GSSPlayerState:GetMoney`.
2. (5.903) Catalogue: `GSSGameState:GetProductBuyPrice` x12 (day-dependent curve).
3. (9.122) **`PC_OrderList:TryOrderProducts`** (N) with **no UFunction children**.
4. (9.139, next frame) `Money_Widget_WBP_C:MoneyUpdate` x2 (HUD and PC widget), `WBPHud_Money_Anim_C:PlayMinusAnimation`, `QuestChallengeManager:StatUpdated`, `GSSGameState:AddBoughtActor`. `MoneyUpdate` is the widget's handler for `OnCharacterMoneyDelegate` (same three parameters, bound in its ubergraph), so **the delegate fires for native changes too**.

### Trunk loot

Each new car with a lootable trunk runs `00_MaskBack_C:RandomAwards`, `BackMask:AwardMoney`, `InventoryComponent:AddMoneyInventory` on the car's `ItemInventory` (55 times across all traces). This is RNG at spawn: `NewMoney=4.614643` for a `NewCar_06`, `8.090564` for a police car (`register-checkout-params.log`).
Looting (bytecode, `00_MaskBack_C:ExecuteUbergraph_00_MaskBack`): it reads `InventoryComponent.money` and pays it with **`GSSPlayerState:AddMoney`**, plus `StatKeeper:AddValue`, `SetMoneyLooted` and collectible cards. A client looting pays the shared wallet through `MoneyDelta`, but the amount is whatever its own copy of the car rolled *(hypothesis)*.

### Other money calls (bytecode)

| Caller | Call | What *(hypothesis where not traced)* |
|---|---|---|
| `BP_TechTreeManager_C:PayCost`, `P_PC_Warehouse_C:PayForWarehouse`, `P_PC_Workshop_C:PayForWorkshop`, `PC_DecorationBase_WBP_C` ubergraph | `AddMoney` (+ `AddContractPoints`) | Upgrades and sectors (`building.md`) |
| `WBP_ScheduleEmployee_C` ubergraph, `PC_Employe_C` ubergraph | `HasEnoughMoney`, `AddMoney`, `AICharacterBase:AddMoney` | Paying wages by hand (`workers.md`) |
| `Lottery_WBP_C` ubergraph | `HasEnoughMoney`, `SubtractMoney` | Lottery ticket |
| `Decal_Slot_C` ubergraph (airbrush picker) | `HasEnoughMoney`, `AddMoney(-Price, bTrackEconomy=false)` | A sticker design, after the design is added to the station's list. A client's price reaches the host through the wallet watcher; the design itself through `DecalDesignShare` (`tools.md`) |
| `ComputerRacing_C:SimpleInteraction`, `GSS_Minigolf_StartButton_BP_C:SimpleInteraction` | `GetMoney`, `AddMoney` | Minigame fee or prize |
| `DarkPortal_BP_C:ContinueJourney`, `WBP_SaveSlot_C` ubergraph | `SubtractMoney` | Fare to another map (DLC; `save.md`) |
| `WBP_CampersStatus_C` ubergraph | `HasEnoughMoney`, `AddMoney` | RV camp (DLC) |
| `Event_MoneyTransfer_C` ubergraph | `AddMoney` | Money moved between maps (DLC) |
| `PlayerCharacter_BP_C` ubergraph | `AddMoney` | Debug +5000, only with `bDebugMode` set |
| `GSSPlayerController_BP_C:Cheat_AddMoney` | `AddMoney` | Cheat |

Native only (no Blueprint caller): `TryOrderProducts`, `UPC_FuelOrder:TryOrderFuel`, loans, `TryToPaySalary`, `RecievePassiveIncome`, `HandleAction`.

### Recurring costs

Checked for the "Bills, expenses and rent" card: **in the base game, wages and loans are the only money that leaves the wallet on a timer.** There is no rent, bill, tax, electricity or upkeep charge.

Evidence:
- **Exe call graph** (build 22000268). Native `AddMoney` (0x1414e7160) has 38 call sites and `SubtractMoney` (0x141515d60) 3. Every base-game caller is a player action: `OrderProducts`, `OrderFuel`, `OrderPainting` (`services.md`), `DirectBuy`, `BuyCards`, `SellItem`, PC Tools `TryUnlockItem`, `PayUpgradeCost`, the hammer's floor and wall swaps, `RequestLoan`, `PayLoan`, the lottery, `LoadPlayer`, `DebugAddMoney`, and `UAddMoneyGameAction` (quest and upgrade rewards, run on the host). The one timed caller is `UEmployeeShift::TryToPaySalary` (0x1415637a0).
- **Bytecode:** every Blueprint `AddMoney` / `SubtractMoney` is in the table above; all are player actions or customers.
- **Yield types:** `EEconomyDetailedYieldType` has no rent, bill or tax entry. `INVESTOR_SHAER` and `SALE_FEE` exist but nothing in the bytecode passes them.
- **Electricity:** the generator only switches on, at no cost. `time.md`: no day-end economy runs at midnight.
- **Traces:** the only negative `AddMoney` calls are `SALARIES` (the pay button) and `UPGRADES`.

Wages (`TryToPaySalary`: `HasEnoughMoney(owed)`, then `AddMoney(SALARIES, 1, -owed, ...)` and the worker's own `AddMoney`; it turns autopay off when the wallet is short) are called from `ShiftsManager:NewShiftStarted` and `NextShiftStartsCheck`, `EmployeeShift:OnInitializeTaskCharacter`, `ShiftFinished` and `SetEmployeeAutopay` (pays what is owed when autopay is turned on). They are charged once, on the host: clients block `NextShiftStartsCheck` (`ClientAuthority`) and `TryToPaySalary` and `WorkTime` (`WorkerFreeze`), replica workers have no shift, and a client applies the host's autopay by writing `bAutopay` directly (`WorkerPlanRead`), never through `SetEmployeeAutopay`. Loans: `LoanShare`, `BankLoanShare` above.

DLC maps have their own timed costs, all native and none handled yet (DLC work is deferred): the RV camp employee's pay (`ARVCampEmployee::TryPayEmployee`, `PayCooldown`), RV resource refills (`URVResourceManager::TryRefillResources`), RV booking (`AutoBookingLoop`, `TryDismissCustomer`, `TryRefreshInterestedCustomers`, `ClaimSummary`), the sheriff's fine (`USDApplyPenaltyAction`, `SubtractMoney` with `FixedPenalty`), `TransferMoney` and `RecievePassiveIncome` between maps. Each would charge twice if it ran on a client as well, because the wallet watcher forwards a client's own change.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| **Wallet watcher**: `GSSPlayerState:GetMoney` ten times a second | poll | **Both (shipped, `MoneyShare`):** the change detector. It catches native writers (`TryOrderProducts`, wages, loans) that bypass the UFunction hooks |
| `GSSPlayerState:AddMoney` / `SubtractMoney` (N) | post | **Debug (shipped, `[Debug] LogMoney`, `HookProbe`):** logs each call with the object it ran on. Later: label `MoneyState` with the yield type for a feed |
| `AIHumanBase_BP_C:Task Result` (S) | pre | **Client (shipped, `RemoteCheckout`):** blocked on replicas; the result goes to the host as `CheckoutResult`. **Host:** leave it alone |
| `GSSGameState:AddCashMoney` / `AddFuelMoney` / `AddGarageMoney`, `UpdateHappyAngry` (N) | none | Called from `Task Result`, which only the host runs for host customers. Host-side values go out through the field mirror (Sync design); no hook needed |
| `PC_OrderList:TryOrderProducts`, `UPC_FuelOrder:TryOrderFuel`, building purchases | pre | **Client (later):** block and send the owning system's request (`orders.md`, `fuel.md`, `building.md`). Native calls from widget C++ can't be blocked; block the Blueprint button handler instead (ADR 0002) |
| `UActionManagerSubsystem:HandleAction` (N) | pre | **Client:** block game actions that change shared state (including `UAddMoneyGameAction`). Called from C++ only, so the hook may never fire; the objective or upgrade that triggers it must be host-only instead (`quests.md`) |
| `UEmployeeShift:TryToPaySalary`, `RecievePassiveIncome` | pre | **Client:** block (host-only economy). All native, so the hooks may not fire; the host's wallet watcher still catches the money |
| `PC_Bank_WBP_C:OnPayLoan_Event`, `PC_Bank_WBP_C:CustomEvent_0` | block (client) | **Used** (`LoanShare`, `BankLoanShare`): the Blueprint callers of the native `PC_BankTab:PayLoan` / `RequestLoan`. Paying goes to the host (action 180), and so does a new loan (action 181) |
| `Event_LoanEnd_C:CustomEvent_0` | none | Not hooked: no loan spawns `Event_LoanEnd_C` (see "Bank loans") |
| `DE_LoanBiker_C:ExecuteUbergraph_DE_LoanBiker` | pre and post (client), block (client), pre and post (host) | **Used** (`LoanShare`): any wallet change the biker makes on a client is undone. **Used** (`LoanBikerShare`): a client skips the run at entry 268 (the payment); the host reads its wallet around each run to see what its biker took |
| `DE_LoanBiker_C:InitializeEventDisplay`, `FinishEventDisplay` | pre | **Used** (`LoanBikerShare`): the host's start is sent to clients; a client tells the host's scene from its own bikers |
| `GSSPlayerState:GetCredits` (N) | post (client) | **Used** (`LoanBikerShare`): what a biker or `Event_LoanPrologueEnd_C` reads from bytecode on a client is replaced (`set_return`), so no biker of the client's own comes and the host's scene pays and forgives nothing there |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Wallet balance | **host**: one shared wallet, the host's `AGSSPlayerState` | Mirror `MoneyState`; report local changes as `MoneyDelta` (shipped) |
| Customer income (amount, task result, tip, VIP bonus, employee multiplier) | **host** (`Task Result` runs only there for host customers). A client serving one sends `CheckoutResult` (its own minigame's amount and tip); the host clamps it and runs the payout | Block `Task Result` on replicas (shipped) |
| Purchases (orders, fuel, upgrades, decorations, shelves, lottery) | **host** re-checks `HasEnoughMoney` / `CanBePaid` and pays. Use the request and result actions in `core/session/Actions.h` or call forwarding to run the game's own purchase function on the host | Pre-check against the mirrored balance (UI only); send a request; apply the result |
| Prices (buy curves per day, fuel sell price) | **host** (curves depend on the synced day; `SetFuelSellPrice` per `fuel.md`, a call forwarding candidate) | Display only. Client-side price reads are fine once the day matches |
| Station stats (`CashMoney`, `FuelEarnedMoney`, `FuelSpendMoney`, `GarageMoney`), `StatKeeper` | **host** | `StatsShare` (`stats.md`): clients copy the host's totals and send their own changes |
| Popularity (`RenownPopularity.RenownProgress`, `RenownLevel`) | **host** | Field mirror. A write alone doesn't redraw the HUD, and neither does `RenownType:PostRenownChangeEvent`. `GSSGameState:UpdateHappyAngry(Count=0)` and `RenownSubsystem:HandleRenownChange(0)` leave the value alone and fire `Happy_Widget_C:OnHappyAngryUpdated` with the current value and the level's min and max (CoopProbe `renowncheck.lua`, 2026-12-03). The client calls `UpdateHappyAngry(0)` after each write |
| Trunk loot money (RNG at spawn) | **host** | Receive it with the car (spawn sync, `customers.md`) |
| Wages, loans, passive income, `UAddMoneyGameAction` | **host** | Blocked locally; the money arrives as `MoneyState` |
| Credits (prologue loan) | **host** (`LoanShare`) | Copy `LoanState`; undo their own changes; pay through the host (action 180) |
| Loan deadline (`Event_LoanPrologueEnd_C`) and its outcome | **host** | Minute tick blocked; time copied from `LoanState`; finished when the host's ends |
| Bank loans: taking one, its deadline (`Event_LoanPrologueEnd_C`, as for the prologue loan) and the biker | **host** (`BankLoanShare`, `LoanShare`, `LoanBikerShare`) | Ask the host (action 181); copy `LoanState`, spawning the event if missing; minute tick blocked; finished when the host's ends; the biker's scene plays when the host's starts (`LoanBiker`), without its payment |
| Contract points | **host** (same model as money) | Field mirror of `AGSSPlayerState.ContractPoints` (low priority, DLC) |
| Saving the wallet | **host save only** (`FPlayerSave` of the host) | The client's own saves are set aside on join (`game/session/ClientSaves`) |

## Sync design (draft)

### Implemented: shared wallet (protocol 3, `game/economy/MoneyShare`)

Customers used to run on every machine, so the first version shares the **wallet** by watching it rather than by blocking clients:
- Ten times a second, each side reads `GSSPlayerState:GetMoney` on the local `PlayerController.PlayerState` (`game/economy/Wallet`). `core::MoneySync` compares it with the last known balance, so native purchases with no UFunction call are caught too.
- **Client:** any change it didn't make itself goes to the host as `MoneyDelta` (type 31, `f32 delta`, `u32 seq`), numbered by `core::ChangeSeq`. It starts watching only after `Welcome`; the host's first `MoneyState` sets its balance anyway.
- **Host:** adds each delta to its own wallet, then broadcasts the real balance as `MoneyState` (type 30, `f32 balance`, `u8 by`, `u32 seq`), where `by` and `seq` name the delta it answers. It does the same whenever its own wallet changes, and sends it to each player that joins, with `by` 0 and `seq` 0.
- **Client:** on `MoneyState`, it first reports any change since the last tick, then moves its wallet to the host balance. If the wallet can't be read yet, it keeps the latest host balance and applies it once it can.
- **Quick changes on a client:** the host answers every `MoneyDelta` with a `MoneyState`, so after two quick purchases the first answer is older than the client's wallet, and so is a balance the host's own sale broadcast before the delta arrived. The client remembers the newest `seq` it sent (`core::EchoGuard`) and keeps host balances back until a `MoneyState` with its own player id in `by` and that `seq` or a later one arrives; balances from the host's own changes or other players' answers don't release it. The next `MoneyState` replaces a held one, and it is applied 2 s after the last delta at the latest. The desync check skips money meanwhile.
- **Applying a balance:** through `AddMoney` / `SubtractMoney` with `bTrackEconomy = false`, `NOT_RELEVANT` yield types and `MoneyType Normal`. The HUD animates as usual, and the PC economy charts don't count it a second time. A client's chart entries reach the host separately, as `EconomyAdd` (`stats.md`, "Implemented: a client's own chart additions").
- A failed `SubtractMoney` (not enough money) is answered with the real balance, so a client never stays ahead of the host.
- `[Sharing] ShareMoney` (default on) turns it off. Both sides must agree.

Known limits:
- With `LoadHostWorld` the client starts from the host's save, so its wallet is the host's from the start. When it leaves, its own saves come back (`game/session/ClientSaves`).
- Quest and stat side effects of the mod's own `AddMoney` calls are untested (`AddMoney` calls `QuestChallengeManager:StatUpdated`).

### Doubled wallet after joining (fixed)

`MoneyShare::on_state` reads `GetMoney`, adds `host - local` and stores the result as the known balance, all in one call. It never adds the host balance on top of an old reading. Every change the client didn't make is reported as `MoneyDelta`, and the host always answers with its real balance, so a lasting client-only doubling needs something outside that loop. Candidates found in the code:
1. **Wrong player state** *(hypothesis, most likely; fixed)*: `Wallet::player_state` took the first `GSSPlayerState` from `FindAllOf` and skipped only unreachable, CDO and archetype objects, not pending-kill ones. The HUD shows the controller's `PlayerState`. If the mod reads a second or stale state holding 0, `adjust` is the whole host balance. If that `AddMoney` lands on the wallet the HUD shows, the shown wallet becomes save plus host while the read one stays 0, and nothing is reported again. The client log then has `couldn't set the wallet to the host's X; it is 0.00`.
2. **Load after start** *(hypothesis)*: the client session starts as soon as the pawn exists (`CoopController::in_game_world`), not when the game has finished loading (`UGSSGameInstance:FinishLoadingGame`, `AGSSGameState:OnGameLoaded`). If the save's money lands after `MoneyState` was applied, and is added rather than set, the client gains the save amount. That change would normally be reported, which doubles the host too; check both logs.
3. **Dropped messages** (code fact, minor; fixed): `on_state` returned early when the wallet couldn't be read, and the host only sends `MoneyState` on join or when its wallet changes. A client that can't read its wallet at join keeps its own balance until the host's next change. And `tick` marks a change as known before `Session::send_to_host`, which drops messages until the session is active, so changes before `Welcome` are never reported.

Fixed: `Wallet` now reads the local controller's `PlayerState` and rejects pending-kill, unreachable, CDO and archetype objects (log `reading the wallet on <object>`). A `MoneyState` the client can't apply is kept and applied from `tick` (`can't read the wallet yet, holding the host's X`, then `wallet readable again, applying the host's X`). A client doesn't watch its wallet before `Welcome` (`watching the wallet: X`). 

**Candidate 2 was the cause** (logs of 2026-12-03, every local smoke test and a Steam session with friends). The pawn exists about a second before the game applies the save: `GetMoney` reads 0 and the clock is still day 0. On the client, `MoneyState` set the wallet to the host's balance, then the save's money landed on top, and the client reported it as a `MoneyDelta`. The host's log shows `AddMoney money=<client's save balance>` about 1.2 s after each `player N joined`, so every join added the joiner's whole balance to the shared wallet (1.9k became 4.3k after two friends joined). Hosting and joining now wait in `CoopController::in_game_world` until `UGSSGameInstance.bIsGameLoading` (0x1A8) is false, for at most 30 s (log: `the save finished loading X s after the player appeared`).

### Credits and the prologue loan

In the prologue the uncle lends the station 5000 as **credits**, a second balance on `AGSSPlayerState` next to the wallet. Quests 29 to 32 take the loan, run a deadline, let the player pay it back on the PC and settle it.

Sources: the objective and event bytecode in `research/extracted/Game/` (`Quests/MainQuestLine/Quest_29_PhoneCall2` to `Quest_32_PhoneCall3`, `Blueprints/Events/Events/Event_LoanPrologueEnd`); three widgets the dump never loaded, read from the pak with `kdis.py`: `PC_Bank_WBP` (`/Game/NewUI/PC/PcInnerTabs/Services/`), `Pay_Off_Request_Loan_WBP` (`/Game/NewUI/PC/PcInnerTabs/Bank/`) and `WBP_LoanEvent` (`/Game/Blueprints/Events/`); headers `GSS2.hpp` and `UHTHeaderDump/GSS2/Public/GSSPlayerState.h`, `PC_BankTab.h`, `Loan.h`. No trace has a loan yet.

**Credits.** `GetCredits()` and `AddCredits(Credits)` are the only way in: the field isn't reflected. It is the float at 0x360 (the exe's `GetCredits` returns it, see "Bank loans" for how the natives were read). The save keeps it as `FPlayerSave.Credits` (+0x1C). It is negative while the loan is owed. `AddCredits` adds to it and broadcasts `OnCharacterCreditsDelegate(CharacterCredits)` (0x340) with the new value.

| Who | What it does with the credits |
|---|---|
| Q29 `MainGame_Q_29_O_01_PhoneCall2_C:FinishObjective` (override) | `AddCredits(-5000)`, `ReFillShelfes` on every shelf, `TrafficManagerSubsystem:StartSpecificEvent('Uncle')`. Its finish actions spawn `Event_LoanPrologueEnd_C` and send `Mail_Uncle_12_C` |
| Q30 `MainGame_Q_30_O_01_CashRegister_C` | `StartObjective` sets `AIManager.bCanGenerateCashRegisterTask` and binds `GlobalEventSubsystem.OnLoanEventTimeRunsOut`, which finishes it early |
| Q31 `MainGame_Q_31_O_01_CollectMoney_C` (`MaxProgress` 5000) | `StartObjective` finishes at once unless the loan event is in `GSSGameState.ActiveEvents` (or listed in `GSSEventsTime`). Otherwise it binds `OnCharacterCreditsDelegate` (progress `5000 - abs(trunc(credits))`) and `OnLoanEventTimeRunsOut` (finish). Its finish grants `GSS_ACH_71_UNCLE_LOAN_PAID` when the credits are exactly 0 |
| Q32 `MainGame_Q_32_O_01_PhoneCall3_C:FinishObjective` (override) | `AddMoney(PRODUCTS, 0, GetCredits() + 5000, false, Normal, NOT_RELEVANT)`, then `AddCredits(-GetCredits())`. Paid in full the wallet gets 5000 back, unpaid it gets nothing: the uncle returns what was paid |
| `PC_Bank_WBP_C` (child of `UPC_BankTab`) | `Refresh` shows Pay while the credits aren't 0 and Request when they are. `OnPayLoan_Event(Value)` calls the native `PC_BankTab:PayLoan(Value)`, then `Refresh`. `CustomEvent_0(LoanAmount)` (its `OnLoanRequested`) calls `PC_BankTab:RequestLoan`. Pay is offered only when the wallet holds more than 0 |
| `Pay_Off_Request_Loan_WBP_C` | The pay dialog: slider up to `min(GetMoney(), abs(GetCredits()))`; Pay all sends `abs(GetCredits())`. Both go out through its `OnPayLoan` delegate to `OnPayLoan_Event` |
| `GSSPlayerState:PayLoan(HowMuchDoYouWantToPay, out HowMuchYouPaid)` | Native (read from the exe). Pays `min(money, asked)`: `AddMoney` with the negative amount, the credits rise by it and `OnCharacterCreditsDelegate` fires; a payment of the whole debt sets them to exactly 0. `PC_BankTab:PayLoan` calls it, then finishes the running `EventClass` event (the bank loan's) when the credits are 0 and writes the debt into `DebtAmmount` |
| `WBP_LoanEvent_C:UpdateTimeProgress(TimeStruct)` | The HUD timer: `$ -credits` and the time left as hours (`Days * 24 + Hours`) and minutes. Redrawn only by the event's minute tick |

**The deadline, `Event_LoanPrologueEnd_C`** (child of `Event_BP_C`, a `UGSSEvent`):
1. `InitializeEventWorld` (the quest's spawn action): `SetCurrenTime({Minutes 0, Hours 6, Days 0})`, then the same as `InitializeEvent` (a load or `SpawnEvent`): bind `GSSGameState.OnGameTimeUpdated` to `CustomEvent` and, if `LoanWidget` isn't there yet, create `WBP_LoanEvent_C` (`WBP_LoanEvent_Tidal_C` on the DLC 7 island) and add it to the viewport.
2. `CustomEvent(UpdatedTime)`, every game minute: `SetCurrenTime(UpdateTime(GetCurrenTime(), -1, 0))`, redraw the widget, then end the event when days, hours and minutes are all <= 0 **or** `GetCredits() >= 0` (unbind, `FinishEvent`). So paying in full ends it at the next game minute.
3. `FinishEvent`: `GSSEvent:FinishEvent`, remove the widget, broadcast `GlobalEventSubsystem.OnLoanEventTimeRunsOut` (Q30 and Q31 finish), and if the credits are still negative and `UnlockableGameplayStuff.Achievement.BikeBeatupQuest` is unlocked (Q32's finish unlocks it) or the player is on the DLC 7 island, `GSSGameState:AddEventDisplay(DE_LoanBiker_C)`.
4. `OnPayLoanStarted(ObjectiveStarted)` broadcasts `OnLoanEventTimeRunsOut` and finishes the given objective. Nothing in the extracted assets calls it.

The time left is the event's own clock (`GetCurrenTime`, presumably `GSSEventTime.CurrentTime`, *hypothesis*), counted down from 6 game hours, not a date on the game clock.

#### Implemented: credits and the loan deadline (`game/economy/LoanShare`)

Runs with `[Sharing] ShareMoney`. Pure logic in `core/sync/LoanSync` (`LoanHost`, `LoanClient`, `loan_payment`, `loan_pay_fix`), tests in `mod/tests/test_loan.cpp`. In co-op the station has one loan, the host's player state's credits.
- **Host:** four times a second (once a second while nothing is owed and no timer runs, and on the next tick after `GSSPlayerState:AddCredits` or `PC_BankTab:RequestLoan` ran) it reads `GetCredits` on the local controller's player state and `GetCurrenTime` of the `Event_LoanPrologueEnd_C` in `ActiveEvents`, and broadcasts `LoanState` (type 33: f32 credits, bool timer, `EventClock` left) when the credits move by 0.01 or more, the timer starts or stops, or a minute passes. Joiners get one too.
- **Client credits:** after each `LoanState`, and four times a second (slowed and woken like the host's poll), it compares its `GetCredits` with the host's and calls `AddCredits` with the difference, so `OnCharacterCreditsDelegate` listeners (quest 31, the HUD timer) see the host's value. A change its own game made (quest 29 or 32 finishing here) is undone the same way and logged; nothing is ever reported to the host. The bank tab (`PC_Bank_WBP_C:Refresh`) and the timer widget are redrawn after each change.
- **Paying:** a client's `PC_Bank_WBP_C:OnPayLoan_Event` is blocked and its `Value` sent as action 180 (f32 amount). The host caps it at the debt and its wallet (`loan_payment`), calls its own `GSSPlayerState:PayLoan`, and then does by hand whatever that left undone of "money out, credits in" (`loan_pay_fix`: `SubtractMoney(LOAN, ..., bTrackEconomy true)` and/or `AddCredits`), so the payment lands once whatever the native function covers. The money reaches clients as `MoneyState`, the credits as `LoanState`. The reply carries the amount the credits rose by.
- **New loans:** taken by the host for the client ("Bank loans").
- **The loan biker:** a client's `DE_LoanBiker_C` (the prologue event's `FinishEvent` can show it here) would pay the debt out of its own wallet with `PayLoan`, which `MoneyShare` would forward on top of the host's biker. A pre and post hook on its ubergraph, latent parts included, undoes any wallet change it makes, like quest 32's.
- **Deadline:** a client's `Event_LoanPrologueEnd_C:CustomEvent` (the minute tick) is blocked, so its copy never counts down or ends by itself. While the host's timer runs, the client sets its copy's time with `SetCurrenTime` whenever days, hours or minutes differ, and redraws the widget. When the host's timer has been off for 3 s (`LoanClient::k_finish_grace`) and a copy still runs here, it calls the copy's `FinishEvent`, which removes the widget, broadcasts `OnLoanEventTimeRunsOut` locally and shows the loan biker under the same conditions as on the host (the credits already match).
- **Quest 32's money:** a client running `MainGame_Q_32_O_01_PhoneCall3_C:FinishObjective` would pay `credits + 5000` into its own wallet, which `MoneyShare` would forward as a `MoneyDelta` on top of the host's own payment. A pre and post hook on that function reads the wallet around it and takes any change back before the wallet sync sees it.
- **What it assumes of the quest sync:** the loan event is spawned on each client by the quest sync (quest 29's `SpawnEventGameAction`, or `EventShare`'s `SpawnEvent`); `LoanShare` never spawns it and only logs `the host's loan timer runs (...), but this game has no loan event` when it is missing. The host runs quest 29's and 32's finish overrides once for the station, whoever triggered them. A client's own run of those overrides is harmless (credits undone, quest 32's money taken back).
- Log lines (subsystem `loan`, category money): host `the loan timer runs: 6h 00m left, credits -5000.00`, `player N paid X of the loan (PayLoan said P; by hand: money M, credits C); credits Y`, `the loan timer ended, credits Y`; client `sharing the host's loan: credits X, timer ...`, `following the host's loan timer: Hh MMm left`, `asked the host to pay X of the loan`, `the host took X of the loan`, `this game changed the credits to X; set back to the host's Y`, `quest 32 changed the wallet by +X here; undone, the host's copy changes the shared wallet` (or `the loan biker changed ...`), `the host's loan timer ended; ending this game's`.

Open:
- [x] `GSSPlayerState:PayLoan` does both halves? Yes, read from the exe. The host log should say `by hand: money 0.00, credits 0.00`.
- [x] `AddCredits` broadcasts `OnCharacterCreditsDelegate`? Yes, read from the exe.
- [ ] Is the host's finished loan event gone from `ActiveEvents` at once? If not, the host keeps sending the timer and clients keep theirs.
- [x] Loans taken from the bank tab after the prologue: mapped and shared, "Bank loans".

### Bank loans

After the prologue the PC's bank tab lends money on its own terms. Sources: `Event_LoanEnd`, `Loans_DA`, `DE_LoanBiker`, `PC_Bank_WBP` and `Pay_Off_Request_Loan_WBP` exported from the pak with `tools/AssetExport` (`research/extracted/Game/`), and the native functions read from the game's exe (`GSS2-Win64-Shipping.exe`, Steam build 22000268): each class's name table pairs a function name with its exec thunk (`execRequestLoan` is at the address the object dump lists for `PC_BankTab:RequestLoan`), and the bodies were disassembled with capstone. No trace has a bank loan yet.

**The loans** (`/Game/Economy/Loans_DA`, `PC_BankTab.Loans`):

| `LoanAmount` | `PayOffAmount` | `TimeToPayBack` | `VolcanoAngerIncrease` |
|---|---|---|---|
| 100 | 200 | 8 h | 10 |
| 250 | 450 | 12 h | 15 |
| 500 | 800 | 16 h | 25 |
| 1000 | 1400 | 24 h | 40 |
| 2000 | 2500 | 36 h | 60 |

**Taking one.** The Request button shows only while the credits are 0 (`PC_Bank_WBP_C:Refresh`). It opens `Pay_Off_Request_Loan_WBP_C:SetupRequestingLoan(Loans.Loans)`, one button per loan labelled `Conv_FloatToString(LoanAmount)`. Pressing one broadcasts `OnLoanSelected(text)`, which calls the native `PC_BankTab:PickLoan(text)`: `Loans:GetLoan` into `SelectedLoan`, then `ShowValueToReturn` writes the pay-off into the dialog. Accept (while nothing is owed) broadcasts `OnLoanRequested("")` to `PC_Bank_WBP_C:CustomEvent_0`, which calls `PC_BankTab:RequestLoan("")` and `Refresh`. The string is never used; the loan is `SelectedLoan`.

`PC_BankTab:RequestLoan` (native, from the exe), in order:
1. Returns at once unless `SelectedLoan.LoanAmount > 0`. It does not check the credits.
2. An analytics event (`money_loaned`, `amount`).
3. The owning player's `PlayerState`, cast to `AGSSPlayerState`; without one it skips to step 8.
4. `AddMoney(LOAN, Quantity, LoanAmount, bTrackEconomy true, Normal, NOT_RELEVANT)`.
5. `AddCredits(-PayOffAmount)`.
6. `LastLoanVolcanoAngerIncrease = VolcanoAngerIncrease`.
7. `GSSFunctionLibrary::SpawnEvent(owner, {EventClass, bIsEventEnabled false, CurrentTime = TimeToPayBack, MaxTime 0})`. `EventClass` is the tab's class default, `Event_LoanPrologueEnd_C` (in the `PC_Bank_WBP` export), so a bank loan runs the same deadline event as the prologue loan. Seen in game on 2026-12-13: the host's `LoanShare` logged `the loan timer runs: 8h 00m left, credits -200.00` for a bank loan.
8. `DebtAmmount:SetText(abs(GetCredits()))`, with no null check, then plays `PC_Bank_Cue` and clears `SelectedLoan`.

**`Event_LoanEnd_C`**, which nothing spawns (no Blueprint or tab references it), for reference (child of `Event_BP_C`): `InitializeEventWorld` sets its time to 1 day and continues as `InitializeEvent`, which binds `GSSGameState.OnGameTimeUpdated` to `CustomEvent_0` and shows `WBP_LoanEvent_C` (kept in `NewVar_0`, the same widget as the prologue's: `$ -credits` and the time left). Whether `SpawnEvent` runs `InitializeEventWorld` after setting `TimeToPayBack`, so every bank loan gets 24 h, is open *(hypothesis: it keeps `TimeToPayBack`; the trace below settles it)*. Each game minute `CustomEvent_0` counts down by one minute and redraws; when days, hours and minutes are all <= 0 it calls `GSSGameState:AddEventDisplay(DE_LoanBiker_C)` and `FinishEvent`, otherwise it finishes once `GetCredits() >= 0`. `FinishEvent` removes the widget and unbinds; unlike the prologue's it broadcasts nothing. Paying the whole debt through the bank tab finishes the event at once (`PC_BankTab:PayLoan`).

**The biker, `DE_LoanBiker_C`** (a `DE_Base_C` event display, added by `GSSGameState:AddEventDisplay`; the numbers are its ubergraph entry points in `research/extracted/Game/Blueprints/Events/EventsDisplay/DE_LoanBiker.bp.txt`):
1. `InitializeEventDisplay` (1400): `DE_Base_C`'s own (hide the UI, stop the player), then `GetCredits() < 0`, or else `SetLeftTime(0)` and it leaves. A `BikerDecals` level still loaded from the last biker is unloaded.
2. Not on the DLC 7 island: `LoadStreamLevel('Biker_Sequencer')`, then (15) `CreateLevelSequencePlayer(Biker_Seq)` and `Play`; its `OnFinished` goes on at 1706. The sequence plays in that level, so it looks the same for every player wherever they stand *(hypothesis: its cameras and biker are actors of that level, as in `Uncle_Seq`)*.
3. (1706) `UnloadStreamLevel('Biker_Sequencer')`, then (203) `LoadStreamLevel('BikerDecals')` (the graffiti it leaves).
4. (268) `PayLoan(-GetCredits())` (takes what the wallet holds, up to the debt), `UpdateHappyAngry(-100)`, `Delay(1)`.
5. (571) `WBP_MagazineThief_C` with `ThiefType` 1 and `MoneyTook` = what `PayLoan` took, added to the viewport; then (773) `SetLeftTime(0)`, which ends the display, and `AddCredits(-GetCredits())` (the rest of the debt is forgiven).
6. On the DLC 7 island it plays `LS_AngryVolcano_Seq` instead, and pays, shows the widget (`ThiefType` 2 with `LastLoanVolcanoAngerIncrease`) and forgives in one run (2373, 2061, 1770, 773).

The thief widget (`WBP_MagazineThief`, exported with `tools/AssetExport`) only steals goods when the credits are above 0 (`StealBikerProducts`), which they never are here, so for the biker it just shows `-{MoneyTook}$` and holds the player until it is closed.

#### Implemented: bank loans (`game/economy/BankLoanShare`)

Runs with `[Sharing] ShareMoney`, next to `LoanShare`, which carries the credits (`LoanState`), every payment (action 180: the payment is credit based, so bank loans need nothing new) and the deadline, since the bank tab runs the prologue's `Event_LoanPrologueEnd_C`. Pure logic in `core/sync/BankLoanSync` (`find_loan`, `loan_refusal`) and `core/sync/LoanSync`, tests in `mod/tests/test_bank_loan.cpp` and `test_loan.cpp`.
- **A client takes a loan:** its `PC_Bank_WBP_C:CustomEvent_0` is blocked, so its `RequestLoan` never runs and nothing reaches its wallet. The tab's `SelectedLoan.LoanAmount` (set by its own `PickLoan`) goes to the host as action 181 (f32 amount). The host refuses when its credits aren't 0, a loan event already runs, or the amount isn't in its `Loans_DA`. Otherwise it makes a `PC_Bank_WBP_C` that is never shown (`WidgetBlueprintLibrary:Create` with its own controller as owner, which binds `DebtAmmount`), sets its `SelectedLoan` to the host's own list entry and calls its `RequestLoan("")`. The game then pays the loan into the host's wallet, books the debt and spawns the deadline as if the host had taken it, and `MoneyState` and `LoanState` take it to everyone. The reply carries what the wallet got; a refusal shows the client "The host could not take the loan."
- **Timer:** `LoanShare` sends the event's time in `LoanState` and blocks its minute tick on clients. A client with no loan event of its own (after the prologue it has none) spawns one with `GSSFunctionLibrary:SpawnEvent` once the host's timer has run for 5 s without one here (the wait lets a quest's own event turn up first during the prologue; a failed spawn is tried again 5 s later), then follows the host's time and finishes it 3 s after the host's ends.
- **Deadline outcome:** the host's biker takes the money; its payment and forgiven debt reach clients as `MoneyState` and `LoanState`, its popularity loss through the field mirror. Clients play the same scene ("Implemented: the loan biker on clients").
- Log lines (subsystem `loan`): host `the loan timer runs: 8h 00m left, credits -200.00`, `player N took the bank loan of 100.00 (pay back 200.00 in 8h 00m): money +100.00, credits -200.00, deadline event running`, `player N asked for a bank loan of X; not taken: a loan is still owed`, `the loan timer ended, credits 0.00`; client `asked the host for the bank loan of 100.00`, `the host took the bank loan; the wallet got 100.00`, `started the host's loan timer here: 8h 00m left`, `following the host's loan timer: 7h 59m left`, `the host's loan timer ended; ending this game's`.

Open:
- [ ] `RequestLoan` on a tab that is never shown works like on the PC's own tab (owning player, `DebtAmmount` bound by `Create`)? Not tested yet: the 2026-12-13 test took the loan on the host's own tab.
- [ ] The host's deadline is `TimeToPayBack` or 1 day (`SpawnEvent` and `InitializeEventWorld`)? The client copies whichever it is.
- [ ] `SpawnEvent` on a client shows the widget and keeps the copy in `ActiveEvents`, as `EventShare`'s sandstorm does.
- [ ] The host hears `PC_Bank_Cue` when a client's loan is taken.
- [ ] **Trace: a bank loan on the host** (`research/traces/2026-12-12_bank-loan.log`). Single player or host, after the prologue, credits 0. GSSTracer `[Params] Functions`: `:RequestLoan;:PickLoan;:PayLoan;:AddMoney;:AddCredits;:SpawnEvent;:InitializeEvent;:InitializeEventWorld;:SetCurrenTime;:AddEventDisplay;:FinishEvent`. F3 baseline at the PC, then F2: open the bank tab, take the 100 loan, close the PC, F2. Read the timer on the HUD. Second recording: pay 50 back on the bank tab. Third: wait until the timer runs out (sleep if needed) and record the biker. Answers the deadline (the `SetCurrenTime` after `SpawnEvent`), the 8 h vs 24 h question and what the biker takes.

#### Implemented: the loan biker on clients (`game/economy/LoanBikerShare`)

Runs with `[Sharing] ShareMoney`. Pure logic in `core/sync/LoanBikerSync` (`BikerHost`, `BikerScene`), tests in `mod/tests/test_loan_biker.cpp`. Message `LoanBiker` (34, host to clients, reliable): `u8 step` (1 started, 2 paid) and `f32 amount` (the debt it came for, or what it took from the wallet; 0 to 1e8, above 0 for started). Not sent to joiners: a player who joins mid-scene doesn't get it.
- **Host:** a pre hook on its biker's `InitializeEventDisplay` reads the credits; with a debt it sends `LoanBiker` started with the debt. A pre and post hook on the biker's ubergraph reads the wallet around each run; the run where it dropped is the payment, sent once as `LoanBiker` paid.
- **Client, the scene:** on started it calls `GSSGameState:AddEventDisplay(DE_LoanBiker_C)`, so its own biker plays the same sequence, the player held as on the host. The first biker whose `InitializeEventDisplay` runs after that is the host's scene ("ours"); any other is this game's own.
- **Client, the money:** a post hook on the native `GSSPlayerState:GetCredits` replaces what bikers read from bytecode (`HookCall::caller_self`): ours reads the host's debt for its first read (the check that something is owed) and 0 after that; any other biker reads 0 and leaves at once. `Event_LoanPrologueEnd_C` also reads 0 on a client, so its `FinishEvent` (which `LoanShare` calls when the host's timer ends) never sends a biker of its own. The run at entry 268 (`PayLoan`, `UpdateHappyAngry(-100)`, the 1 s delay) is skipped; 1 s later the mod makes the thief widget itself (`ThiefType` 1, `MoneyTook` = the host's figure from paid, or before it arrives what the host's `PayLoan` will take: the shared wallet up to the debt) and calls the biker's `SetLeftTime(0)`. So the client's biker never calls `PayLoan`, `AddCredits` or `UpdateHappyAngry`. `LoanShare`'s wallet guard on the ubergraph stays as a net.
- **DLC 7 island:** that scene pays in the same run as it shows the widget, so nothing is skipped; the client's biker pays and forgives 0 (it reads 0), and its widget shows 0 taken.
- A started that comes while a scene is still playing here is skipped. A requested scene that hasn't started in 120 s, or one that hasn't reached its payment in 300 s, is let go.
- Log lines (subsystem `loan`): host `the loan biker came for the debt of 200.00; the clients play the scene too`, `the loan biker took 150.00 from the wallet; told the clients`; client `the loan biker scene started on the host (debt 200.00); playing it here`, `this game's loan biker plays the host's scene; the money stays the host's`, `the host's loan biker took 150.00 from the shared wallet`, `the loan biker scene reached its payment; skipped here, the host's takes the money`, `the loan biker scene ended here; it showed 150.00 taken`, and when the client's own game sends one, `this game sent a loan biker of its own; it leaves at once, the host's decides`.

Open:
- [ ] `AddEventDisplay` queues a display while another plays (`ActiveEventDisplay` and the `EventsDisplay` list suggest it). If a second biker can start while ours plays, its own `FinishEventDisplay` may give the player back early.
- [ ] `BikerDecals` loads on both machines, and litter sync also shares the host's graffiti: one set or two on the client?
- [ ] Before this, did a client's own `Event_LoanPrologueEnd_C:FinishEvent` (3 s after the host's timer ended, credits still negative) already send a biker there? It is stopped now either way.

### Remaining state

No new message types are needed for most of it:

| What | How | Notes |
|---|---|---|
| Station stats, popularity | Station totals and stat counters: `StatsShare` (`stats.md`). Popularity: a field mirror entry on `RenownPopularity` (`RenownProgress`, `RenownLevel`) | HUD refresh through `UpdateHappyAngry(0)` |
| Contract points | Field mirror on the player state | DLC, later |
| Purchases | Request and result actions, or call forwarding of the game's purchase function | Per system (`orders.md`, `fuel.md`, `building.md`) |
| Wallet labels (yield type, who) | Extra `MoneyState` fields | Only if a money feed is wanted |

Join-in-progress needs `MoneyState` (shipped) and the field mirror snapshot.

## Open questions / next traces

- [x] **Where exactly is the balance?** `AGSSPlayerState.ItemInventory.money`. CoopProbe `reads.lua`, two instances on the same level 2 save: `GetMoney` and the field both read 667.65, and both moved to 679.97 together on a 12.32 register sale.
- [x] **What feeds the economy charts?** Native `UEconomyTrackingSubsystem::AddNewDailyEconomyInfo`, called from C++ by `AddMoney` (only with `bTrackEconomy`), `FinishCashGame`, `FinishFuelMiniGame`, `OrderProducts`, `AddItemToEconomySubsystem` and some DLC functions; not by `AddCashMoney` or `StatKeeper:AddValue` (`stats.md` "Native findings").
- [x] **Economy charts on a client's PC:** the host's (`ChartShare`, protocol 43), and a client's own earnings and spending are counted in the host's chart (`EconomyAdd`, `ChartForwarding`), so every PC shows one station chart.
- [x] **How should a client apply `MoneyState`?** Shipped in `game/economy/Wallet`: `AddMoney` / `SubtractMoney` with the difference, `bTrackEconomy = false` and `NOT_RELEVANT`, so the HUD animates and the charts don't count it.
- [x] **`Task Result` branches:** `AddMoney` is skipped when `money` is 0 *(hypothesis; `NotEqual_FloatFloat` in its call list and the abandoned checkout trace)*. Co-op doesn't depend on it: the host runs `Task Result` unchanged and replicas block it (`RemoteCheckout`).
- [x] **Payout amounts:** a register sale passes the same amount to `Task Result`, `AddMoney` and `AddCashMoney`. Employee skills scale it inside `Task Result` (bytecode), which runs on the host. The client's `CheckoutResult` carries only the base amount (0 to 100000).
- [x] Does `OnCharacterMoneyDelegate` fire for native changes? Yes: `Money_Widget_WBP_C:MoneyUpdate` is its handler and ran after `TryOrderProducts` with no `AddMoney` / `SubtractMoney`. `MoneyShare` polls anyway, since that needs no binding.
- [x] **How does trunk money reach the wallet?** Looting calls `GSSPlayerState:AddMoney` with the trunk's `InventoryComponent.money` (`00_MaskBack_C` ubergraph).
- [x] **Building upgrade payment:** `AddMoney` from `BP_TechTreeManager_C:PayCost`, `PayForWarehouse`, `PayForWorkshop` and the decorations widget (`building.md`). The wallet watcher catches it; the upgrade itself is `building.md`'s.
- [x] Where is `UAddMoneyGameAction` used? In data only: objective actions (`quests.md`) and upgrade actions (`building.md`), run natively by `HandleAction`. Which assets carry one is open in those docs (FModel).
- [x] Product sell prices: there is no setter in this build and no Blueprint calls `GetProductSellPrice`. Only fuel has a player-set price (`fuel.md`), so products need no request message.
- [x] Client's own saved money: kept untouched. `game/session/ClientSaves` backs up the client's world saves on join and puts them back on leave and before the next map loads.
- [x] **Trace: doubled wallet on join.** Candidate 2: the session started before the save finished loading (see above). Check after the fix: no `AddMoney` on the host right after `player N joined`.
- [ ] **Trace: wages** (blocks the wages card). See `workers.md` "Trace: wages": watch `UEmployeeTask:WorkTime`, `EmployeeShift:TryToPaySalary`, `GSSPlayerState:SubtractMoney`, `GSSPlayerState:AddMoney`, and read the wallet before and after each game hour.
- [x] **Where does a bank loan live?** The credits, `LastLoanVolcanoAngerIncrease` and an `Event_LoanEnd_C`, read from the exe and the pak ("Bank loans"). The remaining trace is listed there.
- [ ] **Trace: two players spending at once** (blocks the order request sync, `orders.md`). Shared wallet just above one order's price. Both players place that order on their own PC in the same second. Watch `PC_OrderList:TryOrderProducts` on both and the `MoneyDelta` / `MoneyState` lines. Answers whether the wallet goes negative or one order is refused while its goods still arrive.
- [ ] **Trace: trunk loot on a replica car** (blocks trunk loot sync, `customers.md`). Client, `ShareCustomers` on: lockpick a host customer's trunk. Watch `BackMask:AwardMoney`, `InventoryComponent:AddMoneyInventory`, `GSSPlayerState:AddMoney` (amount) on the client, and the host's `MoneyDelta` line. Answers whether the client pays its own roll.
- [ ] **Trace: quest side effects of the mod's `AddMoney`.** Client with an active "earn money" objective; have the host sell once. Watch `QuestChallengeManager:StatUpdated` and `StatKeeper:AddValue` on the client. Answers whether applying `MoneyState` advances client quests.

### Deferred

- The exact amount `AddCashMoney` gets on a cancelled checkout.
- VIP bonus: applied inside `Task Result` on the host. Tips are not: the register and pump minigames compute them natively and pass them to `CashShop_BP_C:UI_EndOfMinigameNotification(TipMoney)` and `FuelStation_Bp_C:OnExtraMoney(ExtraMoney)`, which only show a popup. The pump's tip is inside `TotalMoney` and `FinishFuelMiniGame` adds `TIP_TIMES` and the TIPS chart entry natively (exe, `satisfaction.md`); for the register it is still open.
- Lottery, minigames, DLC fares, RV camp, money transfer events: low traffic; the wallet watcher already shares their money.

## Sources

- Traces (`research/traces/`):
  - `2026-12-01_fuel-up-with-payment.log`: fuel payout at 6.901 (lines ~249-321)
  - `2026-12-01_register-checkout.log`: three register payouts at 21.534, 41.885, 59.319 (lines ~875-903, ~1760, ~2457)
  - `2026-12-01_customer-visit-angry.log`: abandoned checkout with no `AddMoney`, at 105.054 (lines ~1480-1495)
  - `2026-12-01_pc-order-and-delivery.log`: `GetMoney` at 0.301, `TryOrderProducts` at 9.122, `MoneyUpdate` / `PlayMinusAnimation` at 9.139
  - `2026-12-01_register-checkout-params.log` (with argument values): register payout at 15.932 (lines ~1278-1305), trunk money rolls at 6.682 and 7.615 (lines 698, 818)
  - all traces: `BackMask:AwardMoney` and `InventoryComponent:AddMoneyInventory` (55 calls, car spawns)
- Probe: `research/probe/2026-12-01_reads_probe-host.log` / `-client.log` (wallet reads, line 50 and 70)
- Bytecode (`research/dumps/build-22000268-full/bytecode/`): `AIHumanBase_BP_C`, `00_MaskBack_C`, `Money_Widget_WBP_C`, `BP_TechTreeManager_C`, `P_PC_Warehouse_C`, `P_PC_Workshop_C`, `PC_DecorationBase_WBP_C`, `Lottery_WBP_C`, `DarkPortal_BP_C`, `WBP_SaveSlot_C`, `ComputerRacing_C`, `GSS_Minigolf_StartButton_BP_C`, `WBP_CampersStatus_C`, `Event_MoneyTransfer_C`, `PlayerCharacter_BP_C`, `GSSPlayerController_BP_C`, `WBP_ScheduleEmployee_C`, `PC_Employe_C`, `GSSPlayerState_BP_C`
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`):
  - `GSS2.hpp`: `AGSSPlayerState`, `AGSSGameState`, `UGSSFunctionLibrary`, `UInventoryComponent`, `UEconomyTracker`, `UEconomyTrackingSubsystem`, `UStatKeeper`, `UAddMoneyGameAction`, `UActionManagerSubsystem`, `UMoneyTransferEvent`, `UPC_BankTab`, `ULoansDataAsset`, `UEmployeeShift`, `UGlobalEventSubsystem`, structs `FPlayerSave`, `FGameStateSave`, `FSavedInventory`, `FLoan`, `FGSSStatHolder`
  - `GSS2_enums.hpp`: `EEconomyDetailedYieldType`, `EEconomyGeneralYieldType`, `EMoneyType`, `EEconomyType`, `ERenown_Reasons`
- Pak exports (`research/extracted/Game/`, `tools/AssetExport`): `Blueprints/Events/Events/Event_LoanEnd`, `Economy/Loans_DA`, `Blueprints/Events/EventsDisplay/DE_LoanBiker`, `NewUI/PC/PcInnerTabs/Services/PC_Bank_WBP`, `NewUI/PC/PcInnerTabs/Bank/Pay_Off_Request_Loan_WBP`, `Blueprints/Events/WBP_LoanEvent`
- Exe (`GSS2-Win64-Shipping.exe`, build 22000268, capstone): `PC_BankTab::RequestLoan`, `PC_BankTab::PayLoan`, `AGSSPlayerState::PayLoan`, `AddCredits`, `GetCredits`, `GSSFunctionLibrary::SpawnEvent` (found through the exec thunks in the native name tables)
- Code: `mod/GSSCoop/src/game/economy/MoneyShare.cpp`, `LoanShare.cpp`, `BankLoanShare.cpp`, `core/sync/LoanSync.cpp`, `core/sync/BankLoanSync.cpp`, `Wallet.cpp`, `core/sync/MoneySync.cpp`, `game/CoopJoin.cpp` (`in_game_world`), `game/shop/checkout/RemoteCheckout.cpp`
- Related docs: `fuel.md`, `shop.md`, `orders.md`, `customers.md`, `workers.md`, `building.md`, `quests.md`, `save.md`, `time.md`
