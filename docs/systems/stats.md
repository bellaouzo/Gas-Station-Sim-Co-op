# Station stats

> **Status:** syncing (station totals and players' stat counters, `game/economy/StatsShare`; not traced in co-op yet). The daily economy charts don't sync.
> **Sources:** dump build `research/dumps/build-22000268-full` (`CXXHeaderDump`, `UHTHeaderDump`, `bytecode/`, object dump); traces `2026-12-01_fuel-up-with-payment.log`, `2026-12-01_register-checkout-params.log`, `2026-12-03_host-station-open.log`, `2026-12-01_pc-order-and-delivery.log`, `2026-12-02_fuel-order-tanker-pour.log`.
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
| `AIHumanBase_BP_C:Task Result` | a served customer | host only: clients skip it on replicas and send `CheckoutResult` (`customers.md`) |
| `TakeToilet_C` ubergraph | a customer's toilet task | host's customers |
| `Employee_Cleaning_C`, `Employee_Fuel_C` ubergraphs | employees | wherever employees run (not synced yet, `workers.md`) |
| `CashShop_BP_C` ubergraph | the register minigame (`UI_EndOfMinigameNotification`, traced 15.932 in `register-checkout-params.log`, before `Task Result`) | the machine whose player runs the register |
| `00_MaskBack_C` ubergraph | trunk lockpick and loot | the looting player's machine |
| `CameraSnapPoint_C:OnPaintingFInish` | painting | the painting player's machine |
| `PC_DecorationBase_WBP_C` ubergraph | buying a decoration on the PC | the buying player's machine |
| `DLC_ChunchIsl_ScubaDive_C`, `DLC_ChunchIsl_Windsurf_C` ubergraphs | DLC minigames | the playing player's machine |

The parameters are not in the bytecode lists, so which stat each caller adds is not known, except from the names.

## Flow

### A sale (traced)

`register-checkout-params.log` 15.932: `CashShop_BP_C:UI_EndOfMinigameNotification`, `GSSFunctionLibrary:GetStatKeeper`, `StatKeeper:AddValue` (from the register), then `Task Result`: `GSSPlayerState:AddMoney(PRODUCTS, 1, 12.32, bTrackEconomy=False, Normal, NOT_RELEVANT)`, `GSSGameState:AddCashMoney(12.32)`, `GetStatKeeper`, `StatKeeper:AddValue`. Fuel (`fuel-up-with-payment.log` 6.901) is the same with `AddFuelMoney`. A toilet fee (`host-station-open.log` 65.404) pays `AddMoney(SERVICES, ..., bTrackEconomy=True)`, then `AddValue`.

No `EconomyTrackingSubsystem` or `EconomyTracker` function shows up in any trace, so the chart and lifetime totals are updated inside native code that no hook sees.

### On a client today

- `Task Result` is skipped on replicas and settled on the host by `CheckoutHost` (`customers.md`), so the host's `AddCashMoney` / `AddFuelMoney` and its `AddValue` already count clients' checkouts and fills, and the client's own copies of those totals never move.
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
| `UEconomyTrackingSubsystem:AddNewDailyEconomyInfo*` (N) | none | Called from C++ only; a hook would not fire |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Station money totals, the throw record | **host** | Copy `StationTotals`; send their own game's changes as `StationChanges` (sums as deltas, the record as its new value; the host keeps the larger) |
| Lifetime money earned and spent | **host** | Same as above |
| Daily economy charts | each machine (not synced) | Their own charts. No setter exists and the data has no property, so a copy needs the native storage found first |
| `UStatKeeper` counters | each player's profile; the host's counter also counts clients' actions | Keep counting their own (their achievements and profile file), and send each `AddValue` their own actions made as `StatAdded`; the host repeats it on its own StatKeeper, which feeds its challenges. Not copied to clients: the stats file is per profile and isn't backed up on join (`save.md`), so the host's numbers would end up in the client's profile |
| Stats of customers and employees | host | Their callers' `AddValue` stays local on clients |

## Sync design

### Implemented: station totals and stat counters (game/economy/StatsShare)

`core/sync/StatsSync` (change detection and merging), `game/economy/StationCounters` (reads and writes), `game/economy/StatsShare`. Setting `[Sharing] ShareStats` (on).

| Message | Type | Dir | Channel | Fields |
|---|---|---|---|---|
| `StationTotals` | 250 | host to clients | reliable | `totals`: list (u8 count) of `{u8 counter, f32 value}`; counter at most 31, each once, values finite |
| `StationChanges` | 251 | client to host | reliable | `changes`: same list, not empty. A delta for summed counters, the new value for records |
| `StatAdded` | 252 | client to host | reliable | `u8 stat` (`EGSS_Stat`, below 27), `f32 amount` (finite, not 0, at most 1e6 either way) |

Counters, in wire order (`core::k_station_counters`): 0 `CashMoney`, 1 `FuelEarnedMoney`, 2 `FuelSpendMoney`, 3 `GarageMoney`, 4 `ThrowDistanceRecord` (record), 5 `TotalMoneyEarned`, 6 `TotalMoneySpent`. 0 to 4 are on `AGSSGameState`, 5 and 6 on `UEconomyTrackingSubsystem`.

- **Host:** reads the counters every 0.5 s and broadcasts every readable one when any changed; sends them to each joiner. On `StationChanges` it adds each delta (or keeps the larger record) and writes the field; the next poll sends the result. Changes over 1e7 or non-finite are dropped with a warning. On `StatAdded` it calls `AddValue` on its own character's `StatKeeper`.
- **Client:** the first reading is the baseline. Each poll after `Welcome` sends what moved since the last known values. On `StationTotals` it reports any pending change first, then writes the host's values and takes them as known.
- **Wallet writes:** `Wallet::add` (both sides) puts `TotalMoneyEarned` / `TotalMoneySpent` back if `AddMoney` / `SubtractMoney` with tracking off moved them (logged once as `the wallet write moved the economy totals`).
- Fields are written directly; nothing in Blueprint reads the game state totals, so no redraw call is needed *(hypothesis: the PC economy screen reads them, or `GetTotalMoneyEarned`, when it opens)*.

## Open questions / next traces

- [ ] **Where is the PC economy screen's data read?** No Blueprint calls `GetGeneralEconomyData`, `GetDetailedEconomyData`, `GetTotalYieldOfSelectedDays` or `GetTotalMoneyEarned`, so the screen is native or its widget's bytecode is missing from the dump. A GSSTracer trace of opening the PC's economy app (all tabs) with those functions under `[Params] Functions` answers which totals it shows.
- [ ] **Where does the daily chart data live?** Not on the subsystem. Candidates: `UGSSGameInstance.SaveGameInstance` (0x218) `.SavedEconomyData`, or a native static. CoopProbe: read `SaveGameInstance.SavedEconomyData.SavedDailyEconomyInfo` count before and after a sale; if it grows, the field mirror could copy it (it would need a text limit above 4096 bytes).
- [ ] **Does tracking off really skip the totals?** The `the wallet write moved the economy totals` log line answers it on the first sale.
- [ ] **Does a fuel order add to `FuelSpendMoney`?** Client log: `sent local FuelSpendMoney` after ordering fuel on a client.
- [ ] **Which stat does each player-side caller add?** GSSTracer with `StatKeeper:AddValue` under `[Params] Functions`: register checkout, trunk lockpick, buying a decoration, painting. A client's checkout makes the same two `AddValue` calls as a host checkout (the register's, forwarded, and `Task Result`'s on the host), so it counts as in single player whatever the register adds.
- [ ] **Credit the serving client** (`quests.md` `StatCredit`): the host's `Task Result` for a client's checkout counts in the host's profile, not the client's. Needs the host to send the stat back to that client.
- [ ] Other records (`RepairGameBestResult`, `BestDesertCarTime`, `NumberOfFuelRecords`, `MinFuelRecordVal`, `FuelStrike`) and `BoughtDecorationAmount`: whether larger or smaller is better, and who writes them, is not known.

## Sources

- Traces (`research/traces/`): `2026-12-01_register-checkout-params.log` (15.932), `2026-12-01_fuel-up-with-payment.log` (6.901, lines ~260-275), `2026-12-03_host-station-open.log` (65.404), `2026-12-01_pc-order-and-delivery.log` (9.139), `2026-12-02_fuel-order-tanker-pour.log` (20.721)
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`): `GSS2.hpp` (`AGSSGameState`, `UEconomyTrackingSubsystem`, `UEconomyTracker`, `UStatKeeper`, `FGSSStatHolder`, `FEconomyDayInfo`, `FDetailedEconomyDayInfo`, `FSavedEconomyData`, `UGSSStatSave`, `UGSSSaveGame`, `AGSSPlayerCharacter`, `UGSSGameInstance`), `GSS2_enums.hpp` (`EGSS_Stat`, `EEconomyDetailedYieldType`, `EEconomyGeneralYieldType`); `UHTHeaderDump/GSS2/Public/EconomyTrackingSubsystem.h`, `StatKeeper.h`
- Bytecode: every file calling `StatKeeper:AddValue` (table above); `ThrowMiniGame_Score_C`, `ComputerRacing_C`, `StatDebug_UI_WBP_C`, `EconomyDebug_UI_WBP_C`
- Code: `mod/GSSCoop/src/game/economy/StatsShare.cpp`, `StationCounters.cpp`, `Wallet.cpp`, `core/sync/StatsSync.cpp`
- Related docs: `money.md`, `quests.md`, `save.md`, `customers.md`, `fuel.md`, `time.md`
