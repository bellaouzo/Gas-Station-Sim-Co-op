# Station stats

> **Status:** syncing (station totals and players' stat counters, `game/economy/StatsShare`; a client's serve of a host customer is credited to the client with `StatCredit`, and a garage job to every client who fixed one of its parts; not traced in co-op yet). The PC's daily economy charts follow the host (`game/economy/ChartShare`), and what a client's own game adds to its chart is sent to the host and counted in the host's chart (`game/economy/ChartForwarding`, `EconomyAdd`); neither is tested in game yet.
> **Sources:** dump build `research/dumps/build-22000268-full` (`CXXHeaderDump`, `UHTHeaderDump`, `bytecode/`, object dump); Blueprint bytecode of `AIHumanBase_BP_C:Task Result`, `CashShop_BP_C` and `PC_DecorationBase_WBP_C` read from the pak; native bodies read from the shipping exe (build 22000268); traces `2026-12-01_fuel-up-with-payment.log`, `2026-12-01_register-checkout-params.log`, `2026-12-03_host-station-open.log`, `2026-12-01_pc-order-and-delivery.log`, `2026-12-02_fuel-order-tanker-pour.log`.
> **Needed by:** the "Stats sync (GSSStatHolder)" card; `money.md` (station stats row), `quests.md` (`StatCredit`).

## Summary

The game keeps three kinds of numbers about the station: money totals on the game state (register, fuel and garage earnings, fuel spent), lifetime money earned and spent on the economy subsystem (with day-by-day chart data next to them), and a per-profile list of stat counters (`UStatKeeper`) that feeds timed challenges and achievements. Each machine keeps its own copy of all three. In co-op the host's numbers are the station's: clients should see them, and what a client does should be counted in them exactly once.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AGSSGameState` (`/Script/GSS2.GSSGameState`) | native | Station totals `CashMoney`, `FuelEarnedMoney`, `FuelSpendMoney`, `GarageMoney`, written by `AddCashMoney` / `AddFuelMoney` / `AddGarageMoney`. Minigame records (`ThrowDistanceRecord`, `RepairGameBestResult`, `BestDesertCarTime`, `NumberOfFuelRecords`, ...). All saved in `FGameStateSave` |
| `UEconomyTrackingSubsystem` | native world subsystem | `TotalMoneyEarned` (0x80), `TotalMoneySpent` (0x84), `PassiveIncomeFromOtherMaps` (0x88). The day-keyed chart data is an **unreflected** `TMap<FString, FEconomyDayInfo>` at 0x30, between `UWorldSubsystem` (0x30 bytes) and `TotalMoneyEarned` ("Native findings" below); `GetDailyEconomyInfo` and `SaveEconomyData` return copies of it. Written by `AddNewDailyEconomyInfo`, `AddNewDailyEconomyInfoOrder`, `AddNewDailyEconomyInfoOneOrder`, `AddItemToEconomySubsystem`; read by `GetGeneralEconomyData`, `GetDetailedEconomyData`, `GetTotalYieldOfSelectedDays`. Saved as `UGSSSaveGame.SavedEconomyData` (`FSavedEconomyData`, 0xBF8) |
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
| `UEconomyTrackingSubsystem.TotalMoneyEarned` / `TotalMoneySpent` | float | Lifetime money in and out | every `AddNewDailyEconomyInfo` (native), so every chart add ("Native findings") |
| `UEconomyTrackingSubsystem` + 0x30 (not a property) | `TMap<FString, FEconomyDayInfo>` | PC economy charts, one entry per day and yield type, keyed `"<day>_<yield>"` | `AddNewDailyEconomyInfo` (native), called straight from C++ by `AddMoney` with `bTrackEconomy`, the register and pump finishes, PC orders and a few DLC functions ("Native findings"); no Blueprint calls any `AddNewDailyEconomyInfo*` |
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
- **Native** (direct C++ calls to `UStatKeeper::AddValue`, 0x1414e8ae0, which no UFunction hook sees): `ACarWashStation::FinishCarWashGame` adds `CARS_WASHED` (13) +1; `ACarLift::FinishCarLiftGame` adds `CARS_REPAIRED` (8) +1 to the local player's StatKeeper (getter 0x1413b1a30) only on its garage-worker branch; on the player branch the stat comes from `Task Result` alone (+1 on success), which the finish reaches synchronously through the customer's `OnCharacterMiniGameFinished`; `AFuelStation::FinishFuelMiniGame` adds `TIP_TIMES` (2) +1 on a player's fill that ends within 0.25 L of the target (the pump tip, `satisfaction.md`); `ACashShop::FinishCashGame` adds `SHOP_CUSTOMER_SERVED` (0) +1 only on its employee-cashier branch; `AGSSPlayerState::AddMoney` adds `MONEY_EARNED` (10) for a positive amount, also with tracking off *(hypothesis: read from the branch layout)*; `POPULARITY_LEVEL` (12) is set from the game state; the other direct callers add `ICE_CREAM_CUSTOMERS_SERVED`, `DAYS_SINCE_VOLCANIC_ERUPTION`, `DAYS_SINCE_DEATH` and `DECORATION_FOUND` (DLC and findables).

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
- A client's purchases, trunk loot, painting and DLC minigames run only on the client. The wallet change reaches the host as `MoneyDelta`, which the host applies with `bTrackEconomy=false`. The lifetime totals reach the host as `StationChanges`, and the chart entries the client's game made as `EconomyAdd` ("Implemented: a client's own chart additions").
- So do a client's register checkouts and pump fills of host customers: the client's own `FinishCashGame` / `FinishFuelMiniGame` add the sale to its chart, and the host's `Task Result` adds nothing there (`bTrackEconomy=false`).
- The mod's own wallet writes (`Wallet::add`) use `bTrackEconomy=false` on both sides.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| Read the five `AGSSGameState` counters and the two `UEconomyTrackingSubsystem` totals twice a second | poll (both) | **Shipped (`StatsShare`):** host broadcasts on change; a client reports what its own game changed |
| `/Script/GSS2.StatKeeper:AddValue` (N, called from bytecode) | post (client) | **Shipped:** send `StatAdded` unless inside one of the callers below |
| `AIHumanBase_BP_C:Task Result`, `TakeToilet_C:ExecuteUbergraph_TakeToilet`, `Employee_Cleaning_C:ExecuteUbergraph_Employee_Cleaning`, `Employee_Fuel_C:ExecuteUbergraph_Employee_Fuel` (S) | pre / post (client) | **Shipped:** a depth count, so their `AddValue` stays local. The host counts these for its own customers and employees |
| `GSSPlayerState:AddMoney` / `SubtractMoney` from `Wallet::add` | around the call | **Shipped:** the economy totals are put back if the call moved them, since that money was counted where it was made |
| `/Script/GSS2.FuelStation:FinishFuelMiniGame` (N, called from `FuelMiniGame_C`'s bytecode) | pre / post (client) | **Shipped (`NativeStatWatch`):** the local player's counts are read around it; a rise the `AddValue` hook didn't see (the pump tip's `TIP_TIMES`) is sent as `StatAdded` |
| `/Script/GSS2.StatKeeper:AddValue` (N) | pre (host) | **Shipped:** while the host applies a client's serve, the count is lowered by the amount first so the add leaves it where it was, and the add is credited to the client |
| `CheckoutHost::on_result` (`OnFinishedTask`, `FinishBeginTask`) and `CarWashShare::on_done` (`FinishCarWashGame`) | around the call (host) | **Shipped:** a `StatCreditScope` for the serving player. The host's `Stats` are read before and after, so native adds (`CARS_WASHED`) are caught too |
| `/Script/GSS2.CarLift:FinishCarLiftGame` (N, called from `CarLift_BP_C`'s bytecode) | pre / post (host) | **Shipped (`RepairStats`):** a shared `StatCreditScope` for every client who fixed a part of the car on the lift; the host keeps its own count only if it fixed a part too |
| `BuildingShare::on_buy` (decoration, action 70) | around the call (host) | **Shipped:** the decoration screen's `StatKeeper:AddValue(EXTERIOR_DECORATIONS_BOUGHT, 1)` is made on the host's character inside a `StatCreditScope` for the buyer, since the client's screen never ran (`building.md`, purchase events) |
| `UEconomyTrackingSubsystem:AddNewDailyEconomyInfo*` (N) | none | Called from C++ only; a hook would not fire |
| Read the chart map's keys and each entry's `TotalValue` once a second | poll (both) | **Shipped (`ChartShare`):** host sends the entries whose total moved; a client writes the host's entries back over anything its own game changed |
| The same poll, before the host's entries are written | poll (client) | **Shipped (`ChartForwarding`):** an entry whose total moved since the host's text went in is exported, compared with that text, and its growth sent as `EconomyAdd`; the host adds it to its own entry |
| `QuestShare` catch-up (`before_replay` / `after_replay`) | around the call (client) | **Shipped:** what came before is sent; what the catch-up added becomes the base and is not sent |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Station money totals, the throw record | **host** | Copy `StationTotals`; send their own game's changes as `StationChanges` (sums as deltas, the record as its new value; the host keeps the larger) |
| Lifetime money earned and spent | **host** | Same as above |
| Daily economy charts | **host**, with every player's additions | Copy the host's entries (`EconomyDay`, `EconomyDayKeys`) into their own map. What their own game adds is sent as `EconomyAdd` first; the host adds it to its entry and sends the entry back like any other change |
| `UStatKeeper` counters | each player's profile, counting only that player's own work | Keep counting their own (their achievements and profile file), and send each `AddValue` their own actions made as `StatAdded`; the host repeats it on its own StatKeeper for its challenges, with the host's own count kept. Apply `StatCredit` for the host customers they served. Not copied to clients: the stats file is per profile and isn't backed up on join (`save.md`), so the host's numbers would end up in the client's profile |
| Stats of a client's serve of a host customer (register, fuel, car wash) | the host's game adds them; **credited to the serving client** | The host keeps its own count and sends `StatCredit`; the client adds it to its own StatKeeper (achievements, profile). The challenge count stays on the host |
| Stats of a garage job (`CARS_REPAIRED`) | the host's game adds them; **credited to each client who fixed a part**, and kept by the host only if its player fixed one | Apply `StatCredit` like a serve's |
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

- **Host:** reads the counters every 0.5 s and broadcasts every readable one when any changed; sends them to each joiner. On `StationChanges` it adds each delta (or keeps the larger record) and writes the field; the result goes out on the next tick. Changes over 1e7 or non-finite are dropped with a warning. On `StatAdded` it calls `AddValue` on its own character's `StatKeeper` with the count held: the entry is lowered by the amount before the call and put back after, so the delegate (challenges) sees the add, the achievement check sees the host's own total, and the host's profile doesn't count a client's work.
- **Client:** the first reading is the baseline. Each poll after `Welcome` sends what moved since the last known values. On `StationTotals` it reports any pending change first, then writes the host's values and takes them as known.
- **Wallet writes:** `Wallet::add` (both sides) puts `TotalMoneyEarned` / `TotalMoneySpent` back if `AddMoney` / `SubtractMoney` with tracking off moved them (logged once as `the wallet write moved the economy totals`).
- Fields are written directly; nothing in Blueprint reads the game state totals, so no redraw call is needed *(hypothesis: the PC economy screen reads them, or `GetTotalMoneyEarned`, when it opens)*.

### Implemented: stat credit for a client's serve (game/economy/StatsShare, StatCredit)

`core/sync/StatCreditBook` (what to credit and what to put back), `game/economy/StatCredit` (`StatCreditScope`), `game/economy/PlayerStats` (`StatKeeper.Stats` reads and writes). Part of `ShareStats`.

- **Host:** `CheckoutHost::on_result` (register checkout and pump fill of a host customer) and `CarWashShare::on_done` (a client's hand wash) open a `StatCreditScope` for the sender around the game calls that finish the serve. The scope reads the host player's `Stats`; the `AddValue` pre hook holds each add made on that StatKeeper (count lowered by the amount, so the add puts it back) and books it; at the end the counts are read again and any other rise (a native add) is booked and put back. Station stats are left alone: `MONEY_EARNED`, `HAPPY_EARNED`, `POPULARITY_LEVEL` and the two `DAYS_SINCE_*`. Each booked stat goes to the client as `StatCredit` on the next tick. Log: `player 2's serve added SHOP_CUSTOMER_SERVED +1.00 here; credited to them, the host's own count kept` (info), or `player 2's serve added no personal stats here` (verbose, a failed or cancelled checkout).
- **Client:** calls `AddValue` on its own character's StatKeeper, inside a replay scope so it isn't sent back as `StatAdded`. Its `QuestChallengeManager:StatUpdated` stays blocked (`ChallengeShare`), so its challenge counts still come only from the host. Log: `the host credited SHOP_CUSTOMER_SERVED +1.00 for a serve by this player; the count is now 57` (info).
- **What a serve gives the client now:** a register checkout `SHOP_CUSTOMER_SERVED` +1 (credited) and a tip's `TIP_TIMES` (its own register, as before); a fill `FUEL_CUSTOMER_SERVED` +1 (credited, with the online stat write on the client) and the pump tip's `TIP_TIMES` (its own native call, as before, now also sent to the host as `StatAdded` for its challenges); a hand wash it finishes `CARS_WASHED` +1 (credited). Failed and cancelled serves add nothing, as in single player.
- **Not credited:** a hand wash the host's game finished first (from a client's painted progress) counts for the host.

### Implemented: garage jobs (game/maintenance/RepairStats, core/sync/GarageCredits)

A job ends in the host's own `FinishCarLiftGame`, called from the lift's Blueprint inside the last fix's `UpdateVehiclePart` (a client's fix is made there by action 102) or on a lift press while it is up (`garage.md`, Flow 8). Inside it, the customer's `Task Result` adds `CARS_REPAIRED` +1 to the host player's StatKeeper on success. Several players may have fixed parts of that car.

- **The split:** every client who fixed at least one part gets the whole `CARS_REPAIRED` +1, and the host keeps its own +1 only if its player fixed a part (or parts are still broken at the finish: a garage worker fixes them inside the call, or the job fails and adds nothing). Why a whole count each: the stat is a lifetime count of cars, compared with whole thresholds by `AchievementManager:HandleStatAchievement`, and `OnGSSStatUpdated` passes `int32(AddedValue)`, so a share like 0.5 would never reach an achievement and would read as 0 in a challenge. A player who helped repair a car has repaired a car. The host's challenges still count the car once: while the host doesn't keep it, the add is held as for a serve, so `QuestChallengeManager:StatUpdated` sees +1 and the host's total doesn't move.
- **Host:** `GarageShare::on_fix` records the sender for the part before it calls `UpdateVehiclePart`. `RepairStats` hooks `CarLift:FinishCarLiftGame` (pre and post; UE4SS swaps the native's `Func`, so bytecode calls are seen): before it, it reads the car's parts (`bNeedsFixing` and `bIsBroken`). A part the job needed that is no longer broken was fixed by its recorded client, else by the host's player. If any client fixed a part it opens `StatCreditScope(clients, host_keeps)` and closes it after the call; the car's records are dropped then, or when the car is gone. A client who left before the finish is credited nothing, and their parts don't count as the host's.
- **StatCreditBook:** takes several players; each gets every credit. With `host_keeps` nothing is held or put back, and the credit is the count's rise (the hooked adds are part of it).
- **No wire change:** each client gets the usual `StatCredit` (249).
- **Logs:** host `[GSSCoop/garage] the job on car N is ending; its stats go to player(s) 2, 3, not the host` (or `and the host`), then `[GSSCoop/stats] players 2 and 3's serve added CARS_REPAIRED +1.00 here; credited to each of them, the host's own count kept` (or `and counted for the host too`); a failed job logs `... added no personal stats here` (verbose). Client: `[GSSCoop/stats] the host credited CARS_REPAIRED +1.00 for a serve by this player; the count is now N`.
- **Not verified in game:** that `Task Result`'s add happens inside `FinishCarLiftGame` on this path (bytecode and the native body say so; no trace of a garage job yet), and that the hook sees the bytecode call (as it does for `StatKeeper:AddValue`).
- **Other garage numbers:** the finish's money (`AddGarageMoney`, `AddMoney`), popularity and VIP progress are station values, synced as such. `RepairGameStrike`, `RepairGameLastResult` and `RepairGameBestResult` on the game state are not written by any Blueprint; who writes them natively is not known.

### Implemented: PC daily economy charts (game/economy/ChartShare)

`core/sync/ChartSync` (what changed, reassembly, what to write), `game/economy/EconomyChart` (the map at 0x30), `game/economy/ChartShare`. Part of `[Sharing] ShareStats`.

| Message | Type | Dir | Channel | Fields |
|---|---|---|---|---|
| `EconomyDay` | 233 | host to clients | reliable | `str key` (the game's map key, 1 to 32 printable ASCII bytes without `"`, `\`, `(`, `)`, `,`), `u8 part` (below 64), `bool last`, `blob text` (at most 16384 bytes). One chart entry's `FEconomyDayInfo` as Unreal export text, split into parts sent in order |
| `EconomyDayKeys` | 234 | host to clients | reliable | `keys`: list (u16 count, at most 4096) of `str`, each a valid key, no repeats. Every key of the host's map in its order |

- **Check at session start:** the class's base is 0x30 bytes and no property sits below 0x80; `GetDailyEconomyInfo`'s return value is a 0x50-byte map of `FStrProperty` to the 0x60-byte `EconomyDayInfo` with `TotalValue` a float at 0x58; its exec function still has `lea rdx, [rcx+0x30]` in its first 0x60 bytes. Any miss is one warning, `the PC economy charts won't sync: <why>`, and the map is never touched. The map's own header is checked on every read (counts in range, the used-bit count matching).
- **Host:** once a second, if a hash of the map's keys and totals moved, reads each entry's key and `TotalValue` (every `AddNewDailyEconomyInfo` adds its value there, so a change shows without exporting). Entries whose total moved are exported (`ExportTextItem` of the map's value property) and broadcast as `EconomyDay`; when a key comes or goes, `EconomyDayKeys` goes first. A joiner gets `EconomyDayKeys` straight away and then every entry, 48 KB every 0.25 s. Logs `sending player 2 the PC economy charts (N entries)` and `sent player 2 the PC economy chart history` (info).
- **Client:** keeps the host's texts. Until every listed entry has arrived it only rewrites entries it already has, so the history it loaded from the save stays until the host's has arrived. Then, once a second (skipped while neither its own map's hash nor the host's entries changed): if its map's keys (in order) differ from the host's, the whole map is imported from the host's texts into a temporary map and copied over with `CopyCompleteValue`; otherwise each entry the host changed, or whose `TotalValue` its own game moved, is imported into a fresh `FEconomyDayInfo` and copied over. Its own chart entries are overwritten that way, so the chart is the host's. A rebuild that doesn't give the host's keys is logged once (`the host's PC economy chart didn't import here; waiting for its next change`) and not retried until the host sends again. First full copy logs `using the host's PC economy charts (N entries)` (info).
- **What clients' own spending does:** sent to the host's chart (next section). Its money reaches the host's lifetime totals through `StationChanges`, as before.
- **Not synced:** `PassiveIncomeFromOtherMaps` (reflected; the field mirror could copy it).

### Implemented: a client's own chart additions (game/economy/ChartForwarding)

`core/ExportText` (export text as a tree), `core/sync/ChartAdds` (growth, merge, bookkeeping, reassembly), `game/economy/ChartForwarding`, run from `ChartShare`'s poll. Part of `[Sharing] ShareStats`; both sides need it.

| Message | Type | Dir | Channel | Fields |
|---|---|---|---|---|
| `EconomyAdd` | 23 | client to host | reliable | Same fields as `EconomyDay`: `str key`, `u8 part` (below 64), `bool last`, `blob text` (at most 16384 bytes). What the client's game added to one entry, as `FEconomyDayInfo` export text in parts |

**Choice of what a client's PC shows:** the host's chart, which now holds every player's earnings and spending. That was already the design for protocol 43 (`ChartShare`); this adds the clients' part to it. A client's own local chart would show only what it did itself and lose the host's history.

**Why the growth is sent, not the call:** `AddNewDailyEconomyInfo` is only called from C++, so no hook sees it, and its arguments are changed inside it before they reach the map (a 1.1 bonus on the value under a condition, the yield type from the value's sign unless forced, absolute values, whole amounts; "Native findings"). Repeating the call on the host would apply those rules twice. Instead the client reads what its game stored and the host adds that much to its own entry. The text format keeps it independent of the exact rules.

- **Client, each poll after the host's whole history is in** (`using the host's PC economy charts` logged): before the host's entries are written, every entry whose `TotalValue` moved since its base is exported. The base is the text the host sent when it was written in, or what the entry held when its last growth was sent. `chart_delta` compares the two and keeps only what grew: each sum (`TotalValue`, `Value`, `Amount`, `TotalAmount`) becomes the difference, map pairs (by key) and `GrouppedTypeInfos` rows (by their other fields) that didn't grow are left out, and the fields that name an entry or row (`Day`, `YieldType`, `TypeCategory`, `KeyName`, `ItemName`, `DataTableAssetName`) stay. An entry with no base is new here and goes whole. The text is sent as `EconomyAdd` parts, the entry's current text becomes its base, and `ChartReplica::accept_local` keeps the local entry until the host's next text for it, so the chart doesn't drop the sale for a second. Log: `[GSSCoop/stats] sent the host what this player added to PC economy chart entry 12_0 (+12.32)` (info).
- **Not sent:** what the host's text brings (it becomes the base when written), what a quest catch-up adds (`after_replay` makes it the base; the host counted it), and anything from before the host's history was complete (the chart may still hold the save's history then, so moved entries only take a new base). A failed write leaves the entry's current text as its base, so nothing is sent twice.
- **Host:** joins the parts per player and key (`ChartAddInbox`; a missing part drops the rest until the next part 0; a player who leaves is forgotten). It exports its own entry, adds the growth (`chart_add`: sums add up, missing pairs and rows are appended, every sum must be a number within 1e7) and writes it back with `write_entry`. An entry it doesn't have yet is appended to the whole map's text and written with `write_all`. The lifetime totals are left alone: `StationChanges` already brought them. The next chart poll sends the entry to everyone, the sender included, whose base then becomes the host's text. Log: `[GSSCoop/stats] counted what player 2 added to PC economy chart entry 12_0 here (+12.32)` (info; `, a new entry` when it was added), or once `what player 2 added to PC economy chart entry 12_0 didn't apply here; not counted` (warning, verbose after).
- **Echo:** the host never forwards, and a client compares with the host's own text, so the host's entries never come back.
- **What reaches the host's chart this way:** a client's register checkouts and pump fills (its `FinishCashGame` / `FinishFuelMiniGame`), PC product orders (`OrderProducts`), and anything its game pays with `AddMoney`/`SubtractMoney` with `bTrackEconomy` on that machine (trunk loot, minigames, DLC). Purchases the host makes for a client (decorations and campers, action 70/71; loan payments, action 180) are tracked on the host only, since the client's screen is stopped, so they aren't counted twice.
- **Not verified in game:** the export text's exact shape (the parser takes any `Name=value`, map, array and `NSLOCTEXT(...)` mix), that `ImportText` takes the merged text, and that a write the client keeps (`accept_local`) shows in an open PC screen.
- **Limits:** a growth of `Amount` alone, with `TotalValue` unchanged, isn't seen (the poll watches the total). Additions made in the seconds before the host's history has arrived are not sent. `PassiveIncomeFromOtherMaps` is still not synced.

## Native findings: the chart map (shipping exe, build 22000268)

Image base at dump time 0x7FF648E90000 (`StatKeeper:AddValue`'s exec thunk is `[f: 7FF64A573B00]` in the object dump and 0x1416e3b00 in the exe). Addresses below are exe VAs.

- **`GetDailyEconomyInfo` exec thunk 0x1415e4ee0:** copy-constructs a `TMap` from `this + 0x30` (`lea rdx, [rcx+0x30]` at 0x1415e4f27, `call 0x14147de30`) and assigns it to the result (`call 0x14147e1c0`). `SaveEconomyData` (thunk 0x1415e7280, body 0x141553780) does the same copy (0x1415537b1). So the map is a native member at 0x30, size 0x50, ending where `TotalMoneyEarned` (0x80) starts.
- **Layout (UE 4.27 `TMap` = `TSet` of pairs):** elements `TSparseArray` at +0x00 (data, num, max), allocation bits `TBitArray` at +0x10 (16 inline bytes, secondary pointer +0x20, num bits +0x28, max bits +0x2C), first free +0x30, free count +0x34, hash (inline +0x38, pointer +0x40, size +0x48). Elements are 0x78 bytes: `FString` key at +0, `FEconomyDayInfo` at +0x10 (`Day` +0, `YieldType` +4, `DailyOperations` `TMap<EEconomyDetailedYieldType, FDetailedEconomyDayInfo>` +8, `TotalValue` +0x58), hash next and index at +0x70.
- **`AddNewDailyEconomyInfo` body 0x141529790** (thunk 0x1415e3bd0): reads the day from the object returned by 0x1413acb20 (`[rax+0x400]`, *hypothesis: the game state's day*), builds the key `FString::AppendInt(day)`, `"_"`, `AppendInt(general yield type)` (0x141529f4d to 0x141529f75), then looks it up in `this + 0x30` (0x141529f7e; elements 0x78 apart, key compared at +0). Found: `TotalValue` (+0x58) += value (0x14152a0e0) and the detailed entry is merged into `DailyOperations`; not found: a new `FEconomyDayInfo` is added (0x14152a244). Then `TotalMoneyEarned` (0x80) += value for `REVENUE`, else `TotalMoneySpent` (0x84) += value (0x14152a258 to 0x14152a280). So every chart add also moves a lifetime total.
- **Parameters (body 0x141529790):** the value is multiplied by 1.1 (constant 0x1440616f0) when a check on an object found through a subsystem at game instance + 0xe0 passes (0x1415298a1; *hypothesis: a perk or setting*). `ForcedYieldType` NOT_RELEVANT (2) becomes COST when the value is 0 or below, else REVENUE (0x1415298b1). The stored values are absolute (`andps` with the sign mask) and the amount is truncated to a whole number (`cvttss2si`). With `bAddToGroupedInfoOnly` false, the item name is replaced (0x141529ce5).
- **Who calls it (direct `call`s in `.text` to 0x141529790, each mapped to its function through the exception table's chained unwind data and the UFunction thunks in the object dump):** `AGSSPlayerState::AddMoney` 0x1414e7160 (0x1414e7256, only when `bTrackEconomy`; passes `TypeCategory` None, a fixed item name, `ForcedYieldType` and `bAddToGroupedInfoOnly` true), `ACashShop::FinishCashGame` (0x141323bcb), `AFuelStation::FinishFuelMiniGame` (0x141324b4b, 0x141324e29), `UPC_OrderList::OrderProducts` (0x1414b75db), `UEconomyTrackingSubsystem::AddItemToEconomySubsystem` (0x14152968e), `ADLCDriveInCinemaManager::AddCinemaMoney` (0x14142f64d), `AAuctionsManager::ConfirmSale` (0x14143baec, 0x14143bb6a), a function shared with `SpecialContract:CompleteContract` (0x1413f6573), one virtual function with no direct caller (0x141419c58), and the UFunction's exec thunk (0x1415e3e4a). So a register sale's chart entry comes from `FinishCashGame`, not from `Task Result`'s `AddMoney` (`bTrackEconomy` false).
- **Not read:** how a loaded save fills the map (*hypothesis: `OnWorldBeginPlay` or the save load copies `SavedEconomyData.SavedDailyEconomyInfo` into 0x30*), and whether anything ever removes old days (the sync handles both: the key list is the host's).

## Open questions

- [ ] **Where is the PC economy screen's data read?** No Blueprint calls `GetGeneralEconomyData`, `GetDetailedEconomyData`, `GetTotalYieldOfSelectedDays` or `GetTotalMoneyEarned`, so the screen is native or its widget's bytecode is missing from the dump. A GSSTracer trace of opening the PC's economy app (all tabs) with those functions under `[Params] Functions` answers which totals it shows.
- [x] **Where does the daily chart data live?** An unreflected `TMap<FString, FEconomyDayInfo>` at `UEconomyTrackingSubsystem` + 0x30 ("Native findings"). Synced by `ChartShare`.
- [ ] **Does the client's PC screen redraw from the written map?** It should, since `GetDailyEconomyInfo` and the `Get*EconomyData` functions read 0x30 each call *(hypothesis: the screen asks again when it opens or switches tab; an open screen may need closing and opening)*. Check in game.
- [x] **A client's own tracked spending in the station chart:** sent as `EconomyAdd` and added to the host's entry as text, not by repeating `AddNewDailyEconomyInfo`, which would apply its value rules again and add to `TotalMoneySpent` a second time ("Implemented: a client's own chart additions").
- [x] **What feeds the charts?** `AddNewDailyEconomyInfo`, called from C++ only ("Native findings", callers).
- [ ] **Does tracking off really skip the totals?** The `the wallet write moved the economy totals` log line answers it on the first sale.
- [ ] **Does a fuel order add to `FuelSpendMoney`?** Client log: `sent local FuelSpendMoney` after ordering fuel on a client.
- [x] **Which stat does each player-side caller add?** Answered from bytecode and native bodies ("What each caller adds"). Trunk lockpick and painting are still read from the names only.
- [x] **Credit the serving client** (`quests.md` `StatCredit`): shipped for the register, fuel and the hand wash ("Implemented: stat credit").
- [x] **Garage credit:** every client who fixed a part, the host only if it fixed one ("Implemented: garage jobs"). When the finish runs was read from `CarLift_BP_C`'s bytecode: inside the last fix's `UpdateVehiclePart`.
- [ ] **Does `AddMoney` add `MONEY_EARNED` with tracking off?** If it does (as the native body suggests), every machine already counts all station income through the wallet sync, so it stays a station stat.
- [x] **Pump tips on the host's challenges:** `FinishFuelMiniGame` adds `TIP_TIMES` natively, so the `AddValue` hook never sees it. The client now reads its counts around that call and sends the rise as `StatAdded` (`core/sync/NativeStatWatch`, `satisfaction.md` "Implemented: pump tip stats").
- [ ] Other records (`RepairGameBestResult`, `BestDesertCarTime`, `NumberOfFuelRecords`, `MinFuelRecordVal`, `FuelStrike`) and `BoughtDecorationAmount`: whether larger or smaller is better, and who writes them, is not known. `BoughtDecorationAmount` is a game state field (world save) written natively, not a `StatKeeper` count, so `StatCredit` doesn't cover it.

## Sources

- Traces (`research/traces/`): `2026-12-01_register-checkout-params.log` (15.932), `2026-12-01_fuel-up-with-payment.log` (6.901, lines ~260-275), `2026-12-03_host-station-open.log` (65.404), `2026-12-01_pc-order-and-delivery.log` (9.139), `2026-12-02_fuel-order-tanker-pour.log` (20.721)
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`): `GSS2.hpp` (`AGSSGameState`, `UEconomyTrackingSubsystem`, `UEconomyTracker`, `UStatKeeper`, `FGSSStatHolder`, `FEconomyDayInfo`, `FDetailedEconomyDayInfo`, `FSavedEconomyData`, `UGSSStatSave`, `UGSSSaveGame`, `AGSSPlayerCharacter`, `UGSSGameInstance`), `GSS2_enums.hpp` (`EGSS_Stat`, `EEconomyDetailedYieldType`, `EEconomyGeneralYieldType`); `UHTHeaderDump/GSS2/Public/EconomyTrackingSubsystem.h`, `StatKeeper.h`
- Bytecode: every file calling `StatKeeper:AddValue` (table above); `ThrowMiniGame_Score_C`, `ComputerRacing_C`, `StatDebug_UI_WBP_C`, `EconomyDebug_UI_WBP_C`
- Code: `mod/GSSCoop/src/core/sync/NativeStatWatch.cpp`, `mod/GSSCoop/src/game/maintenance/RepairStats.cpp`, `core/sync/GarageCredits.cpp`, `mod/GSSCoop/src/game/economy/StatsShare.cpp`, `ChartShare.cpp`, `EconomyChart.cpp`, `core/sync/ChartSync.cpp`, `StationCounters.cpp`, `Wallet.cpp`, `ChartForwarding.cpp`, `core/sync/ChartAdds.cpp`, `core/ExportText.cpp`, `PlayerStats.cpp`, `StatCredit.cpp`, `core/sync/StatsSync.cpp`, `core/sync/StatCreditBook.cpp`
- Native bodies (shipping exe, build 22000268): `UEconomyTrackingSubsystem::GetDailyEconomyInfo` thunk 0x1415e4ee0, `SaveEconomyData` 0x141553780, `AddNewDailyEconomyInfo` 0x141529790 and its callers ("Native findings"); `UStatKeeper::AddValue` 0x1414e8ae0 (exec thunk 0x1416e3b00); its direct callers, among them `ACarWashStation::FinishCarWashGame` 0x141322b10, `ACarLift::FinishCarLiftGame` 0x141321ca0 (its only `AddValue`, worker branch, at 0x14132226e), `ACashShop::FinishCashGame` 0x141323430, `AFuelStation::FinishFuelMiniGame` (0x141324880), `AGSSPlayerState::AddMoney` 0x1414e7160
- Related docs: `money.md`, `quests.md`, `save.md`, `customers.md`, `fuel.md`, `time.md`
