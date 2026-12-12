# Station stats

> **Status:** syncing (station totals and players' stat counters, `game/economy/StatsShare`; a client's serve of a host customer is credited to the client with `StatCredit`; not traced in co-op yet). The daily economy charts don't sync.
> **Sources:** dump build `research/dumps/build-22000268-full` (`CXXHeaderDump`, `UHTHeaderDump`, `bytecode/`, object dump); Blueprint bytecode of `AIHumanBase_BP_C:Task Result`, `CashShop_BP_C` and `PC_DecorationBase_WBP_C` read from the pak; native bodies read from the shipping exe (build 22000268); traces `2026-12-01_fuel-up-with-payment.log`, `2026-12-01_register-checkout-params.log`, `2026-12-03_host-station-open.log`, `2026-12-01_pc-order-and-delivery.log`, `2026-12-02_fuel-order-tanker-pour.log`.
> **Needed by:** the "Stats sync (GSSStatHolder)" card; `money.md` (station stats row), `quests.md` (`StatCredit`).

## Summary

The game keeps three kinds of numbers about the station: money totals on the game state (register, fuel and garage earnings, fuel spent), lifetime money earned and spent on the economy subsystem (with day-by-day chart data next to them), and a per-profile list of stat counters (`UStatKeeper`) that feeds timed challenges and achievements. Each machine keeps its own copy of all three. In co-op the host's numbers are the station's: clients should see them, and what a client does should be counted in them exactly once.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AGSSGameState` (`/Script/GSS2.GSSGameState`) | native | Station totals `CashMoney`, `FuelEarnedMoney`, `FuelSpendMoney`, `GarageMoney`, written by `AddCashMoney` / `AddFuelMoney` / `AddGarageMoney`. Minigame records (`ThrowDistanceRecord`, `RepairGameBestResult`, `BestDesertCarTime`, `NumberOfFuelRecords`, ...). All saved in `FGameStateSave` |
| `UEconomyTrackingSubsystem` | native world subsystem | `TotalMoneyEarned` (0x80), `TotalMoneySpent` (0x84), `PassiveIncomeFromOtherMaps` (0x88). The day-keyed chart data comes from `GetDailyEconomyInfo` (returns `TMap<FString, FEconomyDayInfo>`) but has **no property on the subsystem**: the class is 0x98 bytes and ends with `PassiveIncomeFromOtherMaps`. Written by `AddNewDailyEconomyInfo`, `AddNewDailyEconomyInfoOrder`, `AddNewDailyEconomyInfoOneOrder`, `AddItemToEconomySubsystem`; read by `GetGeneralEconomyData`, `GetDetailedEconomyData`, `GetTotalYieldOfSelectedDays`. Saved as `UGSSSaveGame.SavedEconomyData` (`FSavedEconomyData`, 0xBF8) |
| `UStatKeeper` | native component on `AGSSPlayerCharacter` (`StatKeeper`, 0x8E8) | `Stats` (`TArray<FGSSStatHolder>`, 0xC0; `FGSSStatHolder` = `EGSS_Stat StatType` +0, `float Amount` +4). `AddValue(Stat, AddedValue)`, `GetValue`, `SaveStats` / `LoadStats`, delegate `OnGSSStatUpdated`. Saved per profile in `GSS_Stats_<id>.sav` (`UGSSStatSave`), not in the world save |
| `UGSSFunctionLibrary` | native | `GetStatKeeper(WorldContext)` (the local character's), `GetEconomyTracker` |
| `UEconomyTracker` | native component on `AGSSPlayerCharacter` (0x8F0) | Per-product counts (`ProductsManaged`, `FuelManaged`). Only the debug widget `EconomyDebug_UI_WBP_C` reads it; saved in `UGSSStatSave` |
| `AQuestChallengeManager` | native actor | `StatUpdated(Stat, Value)`, called from inside `StatKeeper:AddValue` (traced nesting); timed challenges count stats (`quests.md`) |
| `StatDebug_UI_WBP_C`, `EconomyDebug_UI_WBP_C` | BP widgets | The only Blueprint readers of `StatKeeper:GetValue` and `UEconomyTracker`. Debug only |

`EGSS_Stat` (`GSS2_enums.hpp`): `SHOP_CUSTOMER_SERVED` 0, `FUEL_CUSTOMER_SERVED` 1, `TIP_TIMES` 2, `CAR_TRUNK_LOCKPICK` 3, `TRASH_PICKUP` 4, `DECAL_CLEANED_BROOM` 5, `DECORATION_FOUND` 6, `PAINTING` 7, `CARS_REPAIRED` 8, `EXTERIOR_DECORATIONS_BOUGHT` 9, `MONEY_EARNED` 10, `HAPPY_EARNED` 11, `POPULARITY_LEVEL` 12, `CARS_WASHED` 13, ... `SHADY_TRASH_PICKUP` 26, `MAX` 27.

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AGSSGameState.CashMoney` (0xA44), `FuelEarnedMoney` (0xA48), `FuelSpendMoney` (0xA4C), `GarageMoney` (0xA50) | float | Station money totals per income kind | `AIHumanBase_BP_C:Task Result` (`AddCashMoney`, `AddFuelMoney`, `AddGarageMoney`), the only Blueprint writer; fuel orders may add to `FuelSpendMoney` natively *(hypothesis)* |
| `AGSSGameState.ThrowDistanceRecord` (0xA24) | float | Best trash throw | `GSSGameState:PlayerThrow` (native) *(hypothesis)*; read by `ThrowMiniGame_Score_C` |
| `UEconomyTrackingSubsystem.TotalMoneyEarned` / `TotalMoneySpent` | float | Lifetime money in and out | natively, from tracked wallet changes *(hypothesis: `AddMoney` / `SubtractMoney` with `bTrackEconomy`, native purchases)* |
| Daily economy info (not a property) | `TMap<FString, FEconomyDayInfo>` | PC economy charts, keyed by day | natively, from tracked wallet changes and orders; no Blueprint calls any `AddNewDailyEconomyInfo*` |
| `UStatKeeper.Stats` | `TArray<FGSSStatHolder>` | Lifetime counters per profile, for challenges and achievements | `AddValue` |

### Who calls `StatKeeper:AddValue` (bytecode)

| Caller | Runs for | Where it runs in co-op |
|---|---|---|
| `AIHumanBase_BP_C:Task Result` | a served customer | host only: clients skip it on replicas and send `CheckoutResult` (`customers.md`); for a client's serve the stat is credited to that client |
| `TakeToilet_C` ubergraph | a customer's toilet task | host's customers |
| `Employee_Cleaning_C`, `Employee_Fuel_C` ubergraphs | employees | wherever employees run (not synced yet, `workers.md`) |
| `CashShop_BP_C` ubergraph | the register minigame (`UI_EndOfMinigameNotification`, traced 15.932 in `register-checkout-params.log`, before `Task Result`) | the machine whose player runs the register |
| `00_MaskBack_C` ubergraph | trunk lockpick and loot | the looting player's machine |
| `CameraSnapPoint_C:OnPaintingFInish` | painting | the painting player's machine |
| `PC_DecorationBase_WBP_C` ubergraph | buying a decoration on the PC | the buying player's machine |
| `DLC_ChunchIsl_ScubaDive_C`, `DLC_ChunchIsl_Windsurf_C` ubergraphs | DLC minigames | the playing player's machine |

### What each caller adds (bytecode and native bodies)

- **`Task Result`**, only when `TaskResult` is `TaskSuccess` (0), by the task class: `TakeFuel_C` (or the DLC fuel boat employee task) adds `FUEL_CUSTOMER_SERVED` (1) +1, `GoToCash_C` adds `SHOP_CUSTOMER_SERVED` (0) +1, `GoToCarRepair_C` adds `CARS_REPAIRED` (8) +1. `GoToCarWash_C` and `TakeToilet_C` add no stat. It always reaches the local player's `StatKeeper` through `GSSFunctionLibrary:GetStatKeeper(self)`, so on the host every customer counts for the host player.
- **`CashShop_BP_C`** ubergraph: `TIP_TIMES` (2) +1 when the run was a strike and under 3 s per product (the tip notification).
- **`PC_DecorationBase_WBP_C`** ubergraph: `EXTERIOR_DECORATIONS_BOUGHT` (9) +1 per camera map bought, after `AddMoney(4, 1, price, bTrackEconomy=true)`.
- **Native** (direct C++ calls to `UStatKeeper::AddValue`, 0x1414e8ae0, which no UFunction hook sees): `ACarWashStation::FinishCarWashGame` adds `CARS_WASHED` (13) +1; `ACarLift::FinishCarLiftGame` adds `CARS_REPAIRED` (8) by a computed amount; `AFuelStation::FinishFuelMiniGame` adds `TIP_TIMES` (2); `ACashShop::FinishCashGame` adds `SHOP_CUSTOMER_SERVED` (0) +1 only on its employee-cashier branch; `AGSSPlayerState::AddMoney` adds `MONEY_EARNED` (10) for a positive amount, also with tracking off *(hypothesis: read from the branch layout)*; `POPULARITY_LEVEL` (12) is set from the game state; the other direct callers add `ICE_CREAM_CUSTOMERS_SERVED`, `DAYS_SINCE_VOLCANIC_ERUPTION`, `DAYS_SINCE_DEATH` and `DECORATION_FOUND` (DLC and findables).

### What `StatKeeper:AddValue` does (native body)

1. Returns unless the component's owner is a player character.
2. Broadcasts `OnGSSStatUpdated(Stat, int32(AddedValue))` first, before the count changes. `QuestChallengeManager:StatUpdated` is bound to it, so challenges see every add, native or not.
3. Adds `AddedValue` to the matching `Stats` entry. It never appends one, skips `MONEY_EARNED` at or below 0, and sets `POPULARITY_LEVEL` from the game state instead.
4. Calls `AchievementManager:HandleStatAchievement(Stat, new total)`. **Stat achievements are driven by `StatKeeper`**, so crediting the stat on a player's own `StatKeeper` is enough for them.
5. For `FUEL_CUSTOMER_SERVED` it also writes the total (times 100) to an online stat *(hypothesis: Steam stats or a leaderboard)*.

## Flow

### A sale (traced)

`register-checkout-params.log` 15.932: `CashShop_BP_C:UI_EndOfMinigameNotification`, `GSSFunctionLibrary:GetStatKeeper`, `StatKeeper:AddValue` (from the register), then `Task Result`: `GSSPlayerState:AddMoney(PRODUCTS, 1, 12.32, bTrackEconomy=False, Normal, NOT_RELEVANT)`, `GSSGameState:AddCashMoney(12.32)`, `GetStatKeeper`, `StatKeeper:AddValue`. Fuel (`fuel-up-with-payment.log` 6.901) is the same with `AddFuelMoney`. A toilet fee (`host-station-open.log` 65.404) pays `AddMoney(SERVICES, ..., bTrackEconomy=True)`, then `AddValue`.

No `EconomyTrackingSubsystem` or `EconomyTracker` function shows up in any trace, so the chart and lifetime totals are updated inside native code that no hook sees.

### On a client today

- `Task Result` is skipped on replicas and settled on the host by `CheckoutHost` (`customers.md`), so the host's `AddCashMoney` / `AddFuelMoney` already count clients' checkouts and fills, and the client's own copies of those totals never move. The stat `Task Result` adds goes back to the client (`StatCredit`, below).
- The client's register minigame still runs `CashShop_BP_C`'s own `AddValue` locally, and the host never runs it for that checkout.
- A client's purchases, trunk loot, painting and DLC minigames run only on the client. The wallet change reaches the host as `MoneyDelta`, which the host applies with `bTrackEconomy=false`, so the host's economy totals and charts don't see them.
- The mod's own wallet writes (`Wallet::add`) use `bTrackEconomy=false` on both sides.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| Read the five `AGSSGameState` counters and the two `UEconomyTrackingSubsystem` totals twice a second | poll (both) | **Shipped (`StatsShare`):** host broadcasts on change; a client reports what its own game changed |
| `/Script/GSS2.StatKeeper:AddValue` (N, called from bytecode) | post (client) | **Shipped:** send `StatAdded` unless inside one of the callers below |
| `AIHumanBase_BP_C:Task Result`, `TakeToilet_C:ExecuteUbergraph_TakeToilet`, `Employee_Cleaning_C:ExecuteUbergraph_Employee_Cleaning`, `Employee_Fuel_C:ExecuteUbergraph_Employee_Fuel` (S) | pre / post (client) | **Shipped:** a depth count, so their `AddValue` stays local. The host counts these for its own customers and employees |
| `GSSPlayerState:AddMoney` / `SubtractMoney` from `Wallet::add` | around the call | **Shipped:** the economy totals are put back if the call moved them, since that money was counted where it was made |
| `/Script/GSS2.StatKeeper:AddValue` (N) | pre (host) | **Shipped:** while the host applies a client's serve, the count is lowered by the amount first so the add leaves it where it was, and the add is credited to the client |
| `CheckoutHost::on_result` (`OnFinishedTask`, `FinishBeginTask`) and `CarWashShare::on_done` (`FinishCarWashGame`) | around the call (host) | **Shipped:** a `StatCreditScope` for the serving player. The host's `Stats` are read before and after, so native adds (`CARS_WASHED`) are caught too |
| `BuildingShare::on_buy` (decoration, action 70) | around the call (host) | **Shipped:** the decoration screen's `StatKeeper:AddValue(EXTERIOR_DECORATIONS_BOUGHT, 1)` is made on the host's character inside a `StatCreditScope` for the buyer, since the client's screen never ran (`building.md`, purchase events) |
| `UEconomyTrackingSubsystem:AddNewDailyEconomyInfo*` (N) | none | Called from C++ only; a hook would not fire |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Station money totals, the throw record | **host** | Copy `StationTotals`; send their own game's changes as `StationChanges` (sums as deltas, the record as its new value; the host keeps the larger) |
| Lifetime money earned and spent | **host** | Same as above |
| Daily economy charts | each machine (not synced) | Their own charts. No setter exists and the data has no property, so a copy needs the native storage found first |
| `UStatKeeper` counters | each player's profile, counting only that player's own work | Keep counting their own (their achievements and profile file), and send each `AddValue` their own actions made as `StatAdded`; the host repeats it on its own StatKeeper for its challenges, with the host's own count kept. Apply `StatCredit` for the host customers they served. Not copied to clients: the stats file is per profile and isn't backed up on join (`save.md`), so the host's numbers would end up in the client's profile |
| Stats of a client's serve of a host customer (register, fuel, car wash) | the host's game adds them; **credited to the serving client** | The host keeps its own count and sends `StatCredit`; the client adds it to its own StatKeeper (achievements, profile). The challenge count stays on the host |
| Stats of customers and employees | host | Their callers' `AddValue` stays local on clients |

## Sync design

### Implemented: station totals and stat counters (game/economy/StatsShare)

`core/sync/StatsSync` (change detection and merging), `game/economy/StationCounters` (reads and writes), `game/economy/StatsShare`. Setting `[Sharing] ShareStats` (on).

| Message | Type | Dir | Channel | Fields |
|---|---|---|---|---|
| `StationTotals` | 250 | host to clients | reliable | `totals`: list (u8 count) of `{u8 counter, f32 value}`; counter at most 31, each once, values finite |
| `StationChanges` | 251 | client to host | reliable | `changes`: same list, not empty. A delta for summed counters, the new value for records |
| `StatAdded` | 252 | client to host | reliable | `u8 stat` (`EGSS_Stat`, below 27), `f32 amount` (finite, not 0, at most 1e6 either way) |
| `StatCredit` | 249 | host to one client | reliable | Same fields as `StatAdded`. A stat the host's game added while applying a serve that client made |

Counters, in wire order (`core::k_station_counters`): 0 `CashMoney`, 1 `FuelEarnedMoney`, 2 `FuelSpendMoney`, 3 `GarageMoney`, 4 `ThrowDistanceRecord` (record), 5 `TotalMoneyEarned`, 6 `TotalMoneySpent`. 0 to 4 are on `AGSSGameState`, 5 and 6 on `UEconomyTrackingSubsystem`.

- **Host:** reads the counters every 0.5 s and broadcasts every readable one when any changed; sends them to each joiner. On `StationChanges` it adds each delta (or keeps the larger record) and writes the field; the next poll sends the result. Changes over 1e7 or non-finite are dropped with a warning. On `StatAdded` it calls `AddValue` on its own character's `StatKeeper` with the count held: the entry is lowered by the amount before the call and put back after, so the delegate (challenges) sees the add, the achievement check sees the host's own total, and the host's profile doesn't count a client's work.
- **Client:** the first reading is the baseline. Each poll after `Welcome` sends what moved since the last known values. On `StationTotals` it reports any pending change first, then writes the host's values and takes them as known.
- **Wallet writes:** `Wallet::add` (both sides) puts `TotalMoneyEarned` / `TotalMoneySpent` back if `AddMoney` / `SubtractMoney` with tracking off moved them (logged once as `the wallet write moved the economy totals`).
- Fields are written directly; nothing in Blueprint reads the game state totals, so no redraw call is needed *(hypothesis: the PC economy screen reads them, or `GetTotalMoneyEarned`, when it opens)*.

### Implemented: stat credit for a client's serve (game/economy/StatsShare, StatCredit)

`core/sync/StatCreditBook` (what to credit and what to put back), `game/economy/StatCredit` (`StatCreditScope`), `game/economy/PlayerStats` (`StatKeeper.Stats` reads and writes). Part of `ShareStats`.

- **Host:** `CheckoutHost::on_result` (register checkout and pump fill of a host customer) and `CarWashShare::on_done` (a client's hand wash) open a `StatCreditScope` for the sender around the game calls that finish the serve. The scope reads the host player's `Stats`; the `AddValue` pre hook holds each add made on that StatKeeper (count lowered by the amount, so the add puts it back) and books it; at the end the counts are read again and any other rise (a native add) is booked and put back. Station stats are left alone: `MONEY_EARNED`, `HAPPY_EARNED`, `POPULARITY_LEVEL` and the two `DAYS_SINCE_*`. Each booked stat goes to the client as `StatCredit` on the next tick. Log: `player 2's serve added SHOP_CUSTOMER_SERVED +1.00 here; credited to them, the host's own count kept` (info), or `player 2's serve added no personal stats here` (verbose, a failed or cancelled checkout).
- **Client:** calls `AddValue` on its own character's StatKeeper, inside a replay scope so it isn't sent back as `StatAdded`. Its `QuestChallengeManager:StatUpdated` stays blocked (`ChallengeShare`), so its challenge counts still come only from the host. Log: `the host credited SHOP_CUSTOMER_SERVED +1.00 for a serve by this player; the count is now 57` (info).
- **What a serve gives the client now:** a register checkout `SHOP_CUSTOMER_SERVED` +1 (credited) and a tip's `TIP_TIMES` (its own register, as before); a fill `FUEL_CUSTOMER_SERVED` +1 (credited, with the online stat write on the client) and the pump tip's `TIP_TIMES` (its own native call, as before); a hand wash it finishes `CARS_WASHED` +1 (credited). Failed and cancelled serves add nothing, as in single player.
- **Not credited:** garage repairs. The job ends in the host's own `FinishCarLiftGame` (native `CARS_REPAIRED` by an amount, then `Task Result`'s `CARS_REPAIRED` +1), with no single client to give it to when several players fixed parts. A hand wash the host's game finished first (from a client's painted progress) counts for the host.


- [ ] **Where is the PC economy screen's data read?** No Blueprint calls `GetGeneralEconomyData`, `GetDetailedEconomyData`, `GetTotalYieldOfSelectedDays` or `GetTotalMoneyEarned`, so the screen is native or its widget's bytecode is missing from the dump. A GSSTracer trace of opening the PC's economy app (all tabs) with those functions under `[Params] Functions` answers which totals it shows.
- [ ] **Where does the daily chart data live?** Not on the subsystem. Candidates: `UGSSGameInstance.SaveGameInstance` (0x218) `.SavedEconomyData`, or a native static. CoopProbe: read `SaveGameInstance.SavedEconomyData.SavedDailyEconomyInfo` count before and after a sale; if it grows, the field mirror could copy it (it would need a text limit above 4096 bytes).
- [ ] **Does tracking off really skip the totals?** The `the wallet write moved the economy totals` log line answers it on the first sale.
- [ ] **Does a fuel order add to `FuelSpendMoney`?** Client log: `sent local FuelSpendMoney` after ordering fuel on a client.
- [x] **Which stat does each player-side caller add?** Answered from bytecode and native bodies ("What each caller adds"). Trunk lockpick and painting are still read from the names only.
- [x] **Credit the serving client** (`quests.md` `StatCredit`): shipped for the register, fuel and the hand wash ("Implemented: stat credit").
- [ ] **Garage credit:** who should get `CARS_REPAIRED` when a client fixed the parts? Needs a trace of when `FinishCarLiftGame` runs on the host after a client's last fix.
- [ ] **Does `AddMoney` add `MONEY_EARNED` with tracking off?** If it does (as the native body suggests), every machine already counts all station income through the wallet sync, so it stays a station stat.
- [ ] **Pump tips on the host's challenges:** `FinishFuelMiniGame` adds `TIP_TIMES` natively, so the client hook never sees it and the host's challenge doesn't count a client's pump tip.
- [ ] Other records (`RepairGameBestResult`, `BestDesertCarTime`, `NumberOfFuelRecords`, `MinFuelRecordVal`, `FuelStrike`) and `BoughtDecorationAmount`: whether larger or smaller is better, and who writes them, is not known. `BoughtDecorationAmount` is a game state field (world save) written natively, not a `StatKeeper` count, so `StatCredit` doesn't cover it.

## Sources

- Traces (`research/traces/`): `2026-12-01_register-checkout-params.log` (15.932), `2026-12-01_fuel-up-with-payment.log` (6.901, lines ~260-275), `2026-12-03_host-station-open.log` (65.404), `2026-12-01_pc-order-and-delivery.log` (9.139), `2026-12-02_fuel-order-tanker-pour.log` (20.721)
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`): `GSS2.hpp` (`AGSSGameState`, `UEconomyTrackingSubsystem`, `UEconomyTracker`, `UStatKeeper`, `FGSSStatHolder`, `FEconomyDayInfo`, `FDetailedEconomyDayInfo`, `FSavedEconomyData`, `UGSSStatSave`, `UGSSSaveGame`, `AGSSPlayerCharacter`, `UGSSGameInstance`), `GSS2_enums.hpp` (`EGSS_Stat`, `EEconomyDetailedYieldType`, `EEconomyGeneralYieldType`); `UHTHeaderDump/GSS2/Public/EconomyTrackingSubsystem.h`, `StatKeeper.h`
- Bytecode: every file calling `StatKeeper:AddValue` (table above); `ThrowMiniGame_Score_C`, `ComputerRacing_C`, `StatDebug_UI_WBP_C`, `EconomyDebug_UI_WBP_C`
- Code: `mod/GSSCoop/src/game/economy/StatsShare.cpp`, `StationCounters.cpp`, `Wallet.cpp`, `PlayerStats.cpp`, `StatCredit.cpp`, `core/sync/StatsSync.cpp`, `core/sync/StatCreditBook.cpp`
- Native bodies (shipping exe, build 22000268): `UStatKeeper::AddValue` 0x1414e8ae0 (exec thunk 0x1416e3b00); its direct callers, among them `ACarWashStation::FinishCarWashGame` 0x141322b10, `ACarLift::FinishCarLiftGame` 0x141321ca0, `ACashShop::FinishCashGame` 0x141323430, `AFuelStation::FinishFuelMiniGame` (0x141324880), `AGSSPlayerState::AddMoney` 0x1414e7160
- Related docs: `money.md`, `quests.md`, `save.md`, `customers.md`, `fuel.md`, `time.md`
