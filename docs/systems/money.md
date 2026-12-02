# Money & economy

> **Status:** draft (income and one spend traced; salaries, loans, upgrades and loot pickup not traced).
> **Sources:** `research/traces/2026-12-01_fuel-up-with-payment.log`, `2026-12-01_register-checkout.log`, `2026-12-01_customer-visit-angry.log`, `2026-12-01_pc-order-and-delivery.log`, dump build `research/dumps/build-22000268`. Builds on the money findings in `fuel.md`, `shop.md`, `orders.md` and `customers.md`.

## Summary

Covers the wallet (the money the player spends), every way money comes in or goes out, the station statistics (register, fuel, garage totals, daily economy charts) and popularity (happy/angry), which is paid out in the same call as money.
In co-op every player must see one balance and every sale must be paid exactly once. The engine has no shared wallet, though: **money lives on each player's own `AGSSPlayerState`**. So co-op needs one host-owned wallet that clients only mirror.

Key findings:
- **All customer income goes through one BP function:** `AIHumanBase_BP_C:OnFinishedTask` → `Task Result(TaskClass, RenownReason, TaskResult, money, Instigator)` → `GSSFunctionLibrary:GetGSSPlayerState` → `GSSPlayerState:AddMoney`. Then come the stats (`AddFuelMoney` or `AddCashMoney`, `StatKeeper:AddValue`), a VIP bonus check and popularity (`UpdateHappyAngry`). Fuel and the register both pay this way.
- **`Task Result` doesn't always pay.** In the abandoned checkout (`customer-visit-angry`, 105.054) it skipped `GetGSSPlayerState` / `AddMoney` but still called `AddCashMoney` and `UpdateHappyAngry`. The three register outcomes in `register-checkout` all paid. Most likely `AddMoney` is skipped when `money` is 0 *(hypothesis)*.
- **Spending happens inside native code.** `PC_OrderList:TryOrderProducts` lowers the balance with no `SubtractMoney` UFunction call in the trace; only the HUD reacts (`Money_Widget_WBP_C:MoneyUpdate` → `PlayMinusAnimation`). **So a UFunction hook on `AddMoney` / `SubtractMoney` doesn't see every change.**
- `UAddMoneyGameAction` never appears in a trace. Game actions run through `ActionManagerSubsystem:HandleAction` (upgrades, promotions, objectives), so it is probably a quest or upgrade reward, not customer income *(hypothesis)*.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AGSSPlayerState` → `GSSPlayerState_BP_C` | native → BP | **The wallet.** `AddMoney(DetailedYieldType, Quantity, money, bTrackEconomy, MoneyType, ForcedYieldType)`, `SubtractMoney(DetailedYieldType, Quantity, money, bTrackEconomy, MoneyType)`, `GetMoney`, `HasEnoughMoney`, `PayLoan`, `AddCredits` / `GetCredits`, `AddContractPoints`. Delegates `OnCharacterMoneyDelegate(CharacterMoney, Difference, YieldType)`, `OnCharacterCreditsDelegate`. No money field of its own; the balance is probably `ItemInventory.money` *(hypothesis)* |
| `UGSSFunctionLibrary` | native | `GetGSSPlayerState(WorldContext)` (no player index, so it returns the local player's state *(hypothesis)*), `HasEnoughMoney(PC, RequiredMoney)`, `CanBePaid` / `CanBePaid_Tag` (purchase checks), `GetStatKeeper`, `GetEconomyTracker` |
| `AIHumanBase_BP_C` | BP | Customer. `OnFinishedTask` → `Task Result` **pays out** (see Flow) |
| `AGSSGameState` → `GSSGameState_BP_AiManger_C` | native → BP | Station stats: `AddCashMoney`, `AddFuelMoney`, `AddGarageMoney`; popularity `UpdateHappyAngry(Count, Instaginator, SourceOfRenown, HappyReason)`. Prices: `GetProductBuyPrice(Curve, DayOffset)`, `GetProductSellPrice(ProductName, bSingle)`, `GetFuelBuyPrice(Type, DayOffset)`, `GetFuelSellPrice` |
| `UEconomyTrackingSubsystem` | native world subsystem | Economy charts on the PC: `TotalMoneyEarned` / `TotalMoneySpent`, `AddNewDailyEconomyInfo(Value, Amount, YieldType, ...)`, `AddNewDailyEconomyInfoOrder`, `RecievePassiveIncome`, `SaveEconomyData`. Probably fed by `AddMoney` / `SubtractMoney` when `bTrackEconomy` is true *(hypothesis)* |
| `UEconomyTracker` | native component | Per-product stats: `ProductSold`, `ProductBought`, `FuelSold`, `FuelBought`. Never seen in a trace (called natively, *hypothesis*) |
| `UStatKeeper` | native component | Lifetime stats (`Stats: TArray<FGSSStatHolder>`), `AddValue`, delegate `OnGSSStatUpdated`. Feeds quests and achievements |
| `UInventoryComponent` | native | `money` (0x134), `AddMoneyInventory(NewMoney)`, `OnMoneyStatuedUpdated(LeftMoney)`. Used for the wallet *(hypothesis)* and for trunk loot money on vehicles |
| `ABackMask` → `00_MaskBack_C` | native → BP | Car trunk. `AwardMoney(ChanceToGet, MinMoney, MaxMoney, out Money)` rolls loot money when a car spawns (RNG; see `customers.md`) |
| `UTrafficManagerSubsystem` | native | Fuel sell price (`SetFuelSellPrice`; see `fuel.md`) |
| `UPC_OrderList` | native widget | `TryOrderProducts`: the money check and payment for orders, all native (see `orders.md`) |
| `UPC_BankTab`, `ULoansDataAsset`, `FLoan{LoanAmount, PayOffAmount, TimeToPayBack, VolcanoAngerIncrease}` | native | Loans: `RequestLoan`, `PickLoan`, `PayLoan`. Deadline is an `FTimeStruct` (see `time.md`). Not traced |
| `UEmployeeShift` (`bAutopay`, `TryToPaySalary`), `UGSSFunctionLibrary:GetWorkCostPerHourClass` | native | Employee wages (`SALARIES` yield type). Not traced |
| `UAddMoneyGameAction` (`MoneyToAdd`) via `UActionManagerSubsystem:HandleAction(GameAction, Instigator)` | native | Money from game actions (quest or upgrade rewards *(hypothesis)*). Never traced |
| `UMoneyTransferEvent` → `Event_MoneyTransfer_C` (`Amount`, `FromLevelName`, `TargetLevelName`) | native → BP | Money moved between maps (DLC maps), ticks on game time. Out of scope for now |
| `VIPSubsystem` | native | `IsVIPBonusActive`, checked in every `Task Result` |
| `Money_Widget_WBP_C`, `WBPHud_Money_Anim_C`, `NPC_MONEY_WIDGET_C`, `Happy_Widget_C`, `WBP_Hud_Popularity_Anim_C` | BP widgets | HUD balance (`MoneyUpdate`, `PlayPlusAnimation` / `PlayMinusAnimation`), the floating "+$" over a customer, the popularity bar |
| Enums (`GSS2_enums.hpp`) | | `EEconomyDetailedYieldType` (36 values plus `MAX`: `PRODUCTS`, `GAS`, `SALARIES`, `LOAN`, `TIPS`, `DELIVERY`, ...), `EEconomyGeneralYieldType` (`REVENUE`, `COST`, `NOT_RELEVANT`), `EMoneyType` (`Normal`, `Fuel`, `Cash`, `Garage`) |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AGSSPlayerState.ItemInventory` (0x320) `.money` (0x134) | float | **The wallet.** One per player state, so each machine has its own. The same component also holds the warehouse stock (`shop.md`) | `AddMoney`, `SubtractMoney`, native purchases (`TryOrderProducts`) |
| `AGSSPlayerState.ContractPoints` (0x32C), credits (no field in dump) | float | Secondary currencies (DLC features *(hypothesis)*) | `AddContractPoints`, `AddCredits` |
| `AGSSPlayerState.LastLoanVolcanoAngerIncrease` | int32 | Loan side effect (DLC) | loans |
| save `FPlayerSave.TotalMoney`, `Credits`, `ContractPoints` | float | **Saved wallet**, per player | game save |
| `AGSSGameState.CashMoney` (0xA44), `FuelEarnedMoney` (0xA48), `FuelSpendMoney` (0xA4C), `GarageMoney` (0xA50) | float | Station totals per income kind (also in `FGameStateSave`) | `AddCashMoney`, `AddFuelMoney`, `AddGarageMoney` |
| `AGSSGameState.HappyAmount` (0xB30), `PopularityLevel` (0xB34) | int32 | Popularity (also saved) | `UpdateHappyAngry` → `OnHappyAngryUpdated`, `OnHappyAngryPopularityLevelUp` |
| `UEconomyTrackingSubsystem.TotalMoneyEarned` / `TotalMoneySpent`, daily economy info | float, arrays | PC economy charts, keyed by day | natively, not through `AddMoney`'s `bTrackEconomy` (a register sale passes `False`) |
| `UStatKeeper.Stats` | `TArray<FGSSStatHolder>` | Lifetime stats for quests and achievements | `AddValue` |
| `UInventoryComponent.money` on vehicles (`ABackMask.ItemInventory`) | float | Loot money waiting in a car trunk. **Not in the wallet yet** | `AwardMoney` → `AddMoneyInventory` at car spawn |
| `UTrafficManagerSubsystem.FuelSellPrices` | array | Fuel price (see `fuel.md`) | `SetFuelSellPrice` |
| Product buy price | derived | `GetProductBuyPrice(Curve, DayOffset)`: a curve read at the current day | the day number changes (`time.md`) |

## Flow

### Income: a customer task ends (fuel, register)

From `fuel-up-with-payment.log` (6.901) and `register-checkout.log` (21.534, 41.885, 59.319). The trigger differs (fuel: `AFuelStation:FinishFuelMiniGame`; register: `CashShop_BP_C:UI_EndOfMinigameNotification`), but the payout is the same:

1. `AIHumanBase_BP_C:OnFinishedTask(TaskClass, RenownReason, TaskResult, TotalMoney, Instigator)` (S) → `Task Result` (S) → `GSSFunctionLibrary:LoadTaskIfNeeded` ×3.
2. `GSSFunctionLibrary:GetGSSPlayerState` (N) → **`GSSPlayerState:AddMoney`** (N, `GSSPlayerState_BP_C`) → `Money_Widget_WBP_C:MoneyUpdate` → `WBPHud_Money_Anim_C:PlayPlusAnimation`; `QuestChallengeManager:StatUpdated`.
3. `VIPSubsystem:GetCurrentMapDLC` / `IsVIPBonusActive` → `NPC_MONEY_WIDGET_C:Construct` / `SetReasonImage` (the floating "+$").
4. A second `VIPSubsystem:IsVIPBonusActive`, then the station stat: **`GSSGameState:AddFuelMoney`** (fuel) or **`GSSGameState:AddCashMoney`** (register); `StatKeeper:AddValue` on success.
5. **`GSSGameState:UpdateHappyAngry`** → `QuestChallengeManager:StatUpdated`, `Happy_Widget_C:OnHappyAngryUpdated` → `WBP_Hud_Popularity_Anim_C:PlayPlusAnimation` or `PlayMinusAnimation`, `TestScalingWidget_C:UpdateHappy` per customer in view.

Everything happens in one frame. No `UEconomyTracker` or `UEconomyTrackingSubsystem` UFunction shows up, so the economy charts are fed natively. It isn't through `AddMoney`'s own flag: the register payout passes `bTrackEconomy=False` (below).

Argument values for one register sale (`register-checkout-params.log`, 15.932, VIP bonus inactive):

| Call | Arguments |
|---|---|
| `Task Result` | `TaskClass=GoToCash_C`, `RenownReason=SHOP_CUSTOMER_SERVED`, `TaskResult=TaskSuccess`, `money=12.32`, `Instaginator=None` |
| `GSSPlayerState:AddMoney` | `DetailedYieldType=PRODUCTS`, `Quantity=1`, `money=12.32`, `bTrackEconomy=False`, `MoneyType=Normal`, `ForcedYieldType=NOT_RELEVANT` |
| `GSSGameState:AddCashMoney` | `Count=12.32` |
| `GSSGameState:UpdateHappyAngry` | `Count=1`, `Instaginator=<the customer>`, `SourceOfRenown=SHOP_CUSTOMER_SERVED`, `HappyReason=None` |

So the amount passes through unchanged: the `Task Result` amount is what lands in the wallet and in the register total. A served customer is worth +1 popularity. (`Instaginator` is the game's own spelling.)

### Abandoned checkout (no money)

From `customer-visit-angry.log` (105.054): `CashShop:CancelMinigame` → `UI_EndOfMinigameNotification` → `OnFinishedTask` → `Task Result` → `LoadTaskIfNeeded` ×3, `IsVIPBonusActive`, **`AddCashMoney`**, **`UpdateHappyAngry`** (minus). **No `GetGSSPlayerState` or `AddMoney`.** So `Task Result` branches on the amount or the result. `AddCashMoney` still runs, probably with 0 *(hypothesis)*.

### Spending: PC product order

From `pc-order-and-delivery.log` (see `orders.md`):
1. (0.301) Opening the PC: `Money_Widget_WBP_C:Construct` → `GSSPlayerState:GetMoney`.
2. (5.903) Catalogue: `GSSGameState:GetProductBuyPrice` ×12 (day-dependent curve).
3. (9.122) **`PC_OrderList:TryOrderProducts`** (N) with **no UFunction children**.
4. (9.139, next frame) `Money_Widget_WBP_C:MoneyUpdate` ×2 (the HUD widget and the PC widget) → `WBPHud_Money_Anim_C:PlayMinusAnimation`, `QuestChallengeManager:StatUpdated`, `GSSGameState:AddBoughtActor`. The HUD updates through `OnCharacterMoneyDelegate`, which fires for native changes too *(hypothesis, strongly supported)*.

### Trunk loot (not the wallet)

Each new car with a lootable trunk runs `00_MaskBack_C:RandomAwards` → `BackMask:AwardMoney` → `InventoryComponent:AddMoneyInventory` on the car's `ItemInventory` (55 times across all traces). This is host RNG at spawn (`customers.md`). The amount is rolled right there, a fractional float: `NewMoney=4.614643` for a `NewCar_06` and `8.090564` for a police car in `register-checkout-params.log`. A client rolling its own trunks would get different loot, so trunk money has to come from the host. How looted money reaches the wallet is not traced.

### Not traced yet

Wages (`UEmployeeShift:TryToPaySalary`), loans (`UPC_BankTab:RequestLoan` / `PayLoan`, `AGSSPlayerState:PayLoan`, `UGlobalEventSubsystem.OnLoanEventTimeRunsOut`), building upgrades and decorations (`CanBePaid`), fuel orders (`UPC_FuelOrder:TryOrderFuel`), lottery (`LotteryMachine_BP_C`), passive income (`RecievePassiveIncome`), `UAddMoneyGameAction`.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| **Wallet watcher**: read `GetMoney` (or `ItemInventory.money`) once per game-thread tick | poll | **Host:** the main change detector. When the balance differs from the last one sent, broadcast `MoneyState`. It catches native writers (`TryOrderProducts`, wages, loans) that bypass the UFunction hooks |
| `AGSSPlayerState:AddMoney` / `SubtractMoney` (N) | post | **Host:** label the next `MoneyState` with `DetailedYieldType` / `MoneyType` (for the HUD animation and a feed). Not a replacement for the watcher |
| `AGSSPlayerState:AddMoney` / `SubtractMoney` (N) | pre | **Client:** block every call unless the mod is applying a host `MoneyState` (guard flag). Any local call is a desync bug elsewhere; log it |
| `AIHumanBase_BP_C:Task Result` (S) | pre | **Client:** block it (customers and their results are host-only; `customers.md`, `shop.md`). **Host:** leave it alone. It is the customer-sync hook, not the wallet hook |
| `GSSGameState:AddCashMoney` / `AddFuelMoney` / `AddGarageMoney` (N) | post (host) / pre (client) | **Host:** mark stats dirty → `EconomyStats`. **Client:** block |
| `GSSGameState:UpdateHappyAngry` (N) | post (host) / pre (client) | **Host:** broadcast `PopularityState`. **Client:** block; apply host values and redraw `Happy_Widget_C` |
| `PC_OrderList:TryOrderProducts`, `UPC_FuelOrder:TryOrderFuel`, building purchases | pre | **Client:** block and send the owning system's request (`orders.md`, `fuel.md`, building doc). The host performs the purchase, and its own wallet changes |
| `UActionManagerSubsystem:HandleAction` (N) | pre | **Client:** block game actions that change shared state (including `UAddMoneyGameAction`). Objectives and upgrades run on the host |
| `UEmployeeShift:TryToPaySalary`, `UPC_BankTab:PayLoan` / `RequestLoan`, `RecievePassiveIncome` | pre | **Client:** block (host-only economy). Loan actions from a client become requests *(later)* |
| `Money_Widget_WBP_C:MoneyUpdate` (S) | call | **Client:** after writing the mirrored balance, call it to refresh the HUD if writing the field doesn't fire `OnCharacterMoneyDelegate` *(open)* |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Wallet balance | **host**: one shared wallet, which is the host's `AGSSPlayerState` | Mirror `MoneyState`. Never change it through game logic |
| Customer income (amount, task result, tip, VIP bonus) | **host** (`Task Result` runs only there). A client serving a customer sends its result (`FuelingFinished`, `CheckoutResult`); the host clamps it and runs the payout | Block `Task Result`; send the system's result message |
| Purchases (orders, fuel, upgrades, decorations, shelves) | **host** re-checks `HasEnoughMoney` / `CanBePaid` and pays | Pre-check locally against the mirrored balance (UI only); send a request; apply the result |
| Prices (buy curves per day, fuel sell price, product sell prices) | **host** (curves depend on the synced day; `SetFuelSellPrice` per `fuel.md`) | Display only. Client-side price reads are fine once the day matches |
| Station stats (`CashMoney`, `FuelEarnedMoney`, `FuelSpendMoney`, `GarageMoney`), economy charts, `StatKeeper` | **host** | Display mirrored stats. Charts: open question |
| Popularity (`HappyAmount`, `PopularityLevel`) | **host** | Apply `PopularityState` |
| Trunk loot money (RNG at spawn) | **host** | Receive it with the car (`TrunkLoot`, `customers.md`) |
| Wages, loans, passive income, `UAddMoneyGameAction` | **host** | Blocked locally |
| Credits / contract points | **host** (same model as money) | Mirror (low priority, DLC) |
| Saving the wallet | **host save only** (`FPlayerSave.TotalMoney` of the host) | Must not save the host's money into the client's own save (save doc) |

## Sync design (draft)

### Implemented: shared wallet (protocol 3, `game/economy/MoneyShare`)

Customers still run on every machine, so the first version shares the **wallet** by watching it rather than by blocking clients:
- Every tick, each side reads `GSSPlayerState:GetMoney` (`FloatProperty ReturnValue`). `core::MoneySync` compares it with the last known balance, so native purchases with no UFunction call are caught too.
- **Client:** any change it didn't make itself goes to the host as `MoneyDelta` (type 31, `f32 delta`).
- **Host:** adds each delta to its own wallet, then broadcasts the real balance as `MoneyState` (type 30, `f32 balance`). It does the same whenever its own wallet changes, and sends it to each player that joins.
- **Client:** on `MoneyState`, it first reports any change since the last tick, then moves its wallet to the host balance.
- **Applying a balance:** this goes through `AddMoney` / `SubtractMoney` with `bTrackEconomy = false`, `NOT_RELEVANT` yield types and `MoneyType Normal`. The HUD animates as usual, and the PC economy charts don't count it a second time.
- A failed `SubtractMoney` (not enough money) is answered with the real balance, so a client never stays ahead of the host.
- `[Features] ShareMoney` (default 1) turns it off. Both sides must agree.

Known limits:
- A client's earlier balance is replaced by the host's when it joins. When it leaves, it keeps the shared balance, and its own save will store that.
- Quest and stat side effects of the mod's own `AddMoney` calls are untested (`OnCharacterMoneyDelegate` listeners).

### Full design

This doc owns the money messages. `shop.md` and `orders.md` sketched `MoneyState` differently; this version replaces both. Purchases use each system's own request and result messages; there is no generic "spend" message, because every purchase has its own checks.

| Message | Dir | Channel | Fields |
|---|---|---|---|
| MoneyState | H→all | reliable, on change (coalesced per tick) | `f32 balance`, `f32 delta`, `u8 detailedYieldType` (`EEconomyDetailedYieldType`, `NOT_RELEVANT` if unknown), `u8 moneyType` (`EMoneyType`), `u8 sourcePlayerId` (0xFF = station/unknown) |
| PopularityState | H→all | reliable, on change | `i32 happyAmount`, `i32 popularityLevel`, `i8 direction` (+1 / -1), `u8 renownReason` (`ERenown_Reasons`) |
| EconomyStats | H→all | reliable, on change, at most 1 Hz | `f32 cashMoney`, `f32 fuelEarned`, `f32 fuelSpent`, `f32 garageMoney`, `f32 totalEarned`, `f32 totalSpent` |
| CurrencyState | H→all | reliable, on change | `f32 credits`, `f32 contractPoints` (DLC, later) |

Join-in-progress needs `MoneyState` (with `delta` 0), `PopularityState`, `EconomyStats` and `CurrencyState`.

## Open questions / next traces

- [x] **Where exactly is the balance?** `AGSSPlayerState.ItemInventory.money`. CoopProbe `reads.lua`, two instances on the same level 2 save: `GetMoney` and the field both read 667.65, and both moved to 679.97 together on a 12.32 register sale. That component is also the warehouse (`shop.md`). Each standalone instance reads its own player state; what `GetGSSPlayerState` returns on a joined client is still unchecked.
- [ ] **How should a client apply `MoneyState`?** Write the field (then refresh with `Money_Widget_WBP_C:MoneyUpdate`), or call `AddMoney` / `SubtractMoney` with the delta and `bTrackEconomy = false` under the guard flag? The second gives the HUD animation for free, but `AddMoney` also calls `QuestChallengeManager:StatUpdated`, which may advance client quests.
- [ ] **`Task Result` branches:** when does it skip `AddMoney` (money = 0? `TaskFalse`?), and what amount reaches `AddCashMoney` on a cancel? GSSTracer logs the arguments now; it needs a trace of a cancelled checkout.
- [ ] **Payout amounts (register answered):** a register sale passes the same amount (12.32) to `Task Result`, `AddMoney` and `AddCashMoney`, with the VIP bonus inactive (see Flow). Still open: a fuel fill, the balance before and after, and what the VIP bonus and tips add.
- [ ] **What feeds the economy charts?** Not `AddMoney`'s `bTrackEconomy`: the register payout passes `False`. Candidates are `AddCashMoney` / `AddFuelMoney` or `StatKeeper:AddValue` calling `UEconomyTrackingSubsystem` natively. If it's one of those, a client must not run them for host sales.
- [ ] Does `OnCharacterMoneyDelegate` fire for native changes (`TryOrderProducts`)? The `MoneyUpdate` at 9.139 suggests yes. If so, binding it is a cleaner detector than polling.
- [ ] **Trace: looting a trunk.** How does `ABackMask.ItemInventory.money` reach the wallet?
- [ ] **Trace: wages** (`TryToPaySalary`: each hour, each shift or each day?), **a loan** (`RequestLoan`, `PayLoan`, the deadline), **a building upgrade** (`CanBePaid` → `SubtractMoney`?) and **a refused purchase** (not enough money).
- [ ] Where is `UAddMoneyGameAction` used (which objectives or upgrades)?
- [ ] Economy charts on a client's PC: mirror the daily economy data on demand, or show "host only"?
- [ ] Product sell prices: where are they set (`GetProductSellPrice`), and is changing them a player action that needs a request message (shop doc)?
- [x] Client's own saved money: kept untouched. `SaveGuard` backs up the client's world saves on join and puts them back on leave and before the next map loads (`ProtectClientSaves`).

## Sources

- Traces (`research/traces/`):
  - `2026-12-01_fuel-up-with-payment.log`: fuel payout at 6.901 (lines ~249-321)
  - `2026-12-01_register-checkout.log`: three register payouts at 21.534, 41.885, 59.319 (lines ~875-903, ~1760, ~2457)
  - `2026-12-01_customer-visit-angry.log`: abandoned checkout with no `AddMoney`, at 105.054 (lines ~1480-1495)
  - `2026-12-01_pc-order-and-delivery.log`: `GetMoney` at 0.301, `TryOrderProducts` at 9.122, `MoneyUpdate` / `PlayMinusAnimation` at 9.139
  - `2026-12-01_register-checkout-params.log` (with argument values): register payout at 15.932 (lines ~1278-1305), trunk money rolls at 6.682 and 7.615 (lines 698, 818)
  - all traces: `BackMask:AwardMoney` → `InventoryComponent:AddMoneyInventory` (55 calls, car spawns)
- Headers (`research/dumps/build-22000268/CXXHeaderDump/`):
  - `GSS2.hpp`: `AGSSPlayerState`, `AGSSGameState`, `UGSSFunctionLibrary`, `UInventoryComponent`, `UEconomyTracker`, `UEconomyTrackingSubsystem`, `UStatKeeper`, `UAddMoneyGameAction`, `UGameAction`, `UActionManagerSubsystem`, `UMoneyTransferEvent`, `UPC_BankTab`, `ULoansDataAsset`, `UEmployeeShift`, `UGlobalEventSubsystem`, structs `FPlayerSave`, `FGameStateSave`, `FSavedInventory`, `FLoan`, `FGSSStatHolder`
  - `GSS2_enums.hpp`: `EEconomyDetailedYieldType`, `EEconomyGeneralYieldType`, `EMoneyType`, `EEconomyType`, `ERenown_Reasons`
  - BP headers: `GSSPlayerState_BP.hpp`, `GSSGameState_BP.hpp`, `Money_Widget_WBP.hpp`, `WBPHud_Money_Anim.hpp`, `NPC_MONEY_WIDGET.hpp`, `Event_MoneyTransfer.hpp`, `AIHumanBase_BP.hpp`
- Related docs: `fuel.md`, `shop.md`, `orders.md`, `customers.md`, `time.md`
