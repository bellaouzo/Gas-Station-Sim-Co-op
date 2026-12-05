# Time of day

> **Status:** syncing (the clock ships: protocol 4, `game/economy/ClockShare`; no world pause in a session: `game/ui/PauseGuard`). Trace-pending: whether `Days` and `Hours` change in the same frame at midnight, and whether a clock write fires the minute delegate.
> **Sources:** `research/traces/2026-12-01_midnight-day-rollover.log`, `2026-12-01_trash-throw-into-container.log`, `2026-12-01_close-station-sign.log`, `2026-12-01_register-checkout.log`, `2026-12-01_customer-visit-angry.log`, `2026-12-01_pc-order-and-delivery.log`, `research/probe/2026-12-01_reads_probe-*.log`, dump build `research/dumps/build-22000268-full` (headers and Blueprint bytecode).
> **Needed by:** the clock and pause cards (done), and every system with a timer: employees and shifts (`workers.md`), events (`quests.md`), deliveries (`orders.md`), loans (`money.md`).

## Summary

Covers the game clock (day, hour, minute), the sky that follows it, everything that runs on a minute or hour tick, midnight, and the pause menu.
In co-op every machine must show the same time, and the work done on each tick must happen once. Many of the tick handlers roll dice (new employee offers, thief events, traffic) or change shared state (shifts, deliveries, deadlines). So **the host owns the clock and broadcasts it. Clients show it, and their own tick side effects are suppressed.**

Key findings:
- **One game minute = 1.0 real second, so one game hour = 60 s** and a day takes 24 real minutes. Hour ticks in `customer-visit-angry` are 60.003 s apart (44.884, 104.887). `PC_DeliveryStatus:CheckForDeliveryStatus(FTimeStruct)` runs exactly once a second in `pc-order-and-delivery`. Per the player, nights run at the same speed and there is no sleep or time skip.
- **The clock is native.** No Blueprint writes `AGSSGameState.TimeStruct`: every Blueprint that touches it only reads it (sky, HUD clock, lights, events, lockpick chance, DLC mails), `GSSGameState_BP_C:ReceiveTick` doesn't touch it, and the native class has no setter UFunction. `TimeOfDay` (minutes since midnight) is the driven value; `Hours` / `Minutes` are rebuilt from it (CoopProbe).
- **The pause menu stops the clock** in single player (the minute tick resumes exactly where it stopped). In a session `PauseGuard` keeps the world running.
- **Midnight is not a game event.** At 00:00 the frame holds only the normal hour-tick handlers plus `Ultra_Dynamic_Sky_BP_C:Midnight`, which the sky's own ubergraph calls. There's no daily summary, save, economy or price call, and customers keep spawning. Day-based code (buy-price curves, daily economy charts) reads the day when it needs it.
- **New employee offers are daily:** `Event_NewEmployee_C` listens to the hour delegate and only calls `RandomEmployees` when the hour matches (midnight in the trace).

## Classes

| Class | Kind | Role |
|---|---|---|
| `FTimeStruct {Minutes, Hours, Days, TimeOfDay}` | struct (0x10) | The game's time value. Also used for every deadline: loans (`FLoan.TimeToPayBack`), events (`FGSSEventTime.CurrentTime` / `MaxTime`), contracts (`TimeLeft`), pay cooldowns, traffic events (`CurrentTrafficEventStartTime`), renown changes |
| `AGSSGameState`, `GSSGameState_BP_AiManger_C` | native, BP | **Holds and advances the clock** (native tick): `TimeStruct` (0x03F8). Delegates `OnGameTimeUpdated(FTimeStruct)` (0x0A70, every game minute) and `OnGameTimeHoursUpdated(int32)` (0x0AB0, every hour). `TotalGameSessionTime` (0x0A68), `bUsing24HTimeFormat` (local setting). Station open state: `bGasStationEnabled`, `OnGastStationOpened`, `OnCloseOpenGasStation` |
| `Ultra_Dynamic_Sky_BP_C` (`/Game/UltraDynamicSky/Blueprints/Ultra_Dynamic_Sky_BP`) | BP (marketplace sky) | Sun, moon, lighting. Own clock fields `Time of Day`, `Internal Time of Day`, `Day Length`, `Animate Time of Day`, `Dawn Time` / `Dusk Time`; `GameStateCodeRef`. Its ubergraph reads `TimeStruct.TimeOfDay`, advances its own time, and calls `Midnight` and the `Sunrise` / `Sunset` delegates. It does not write the game clock |
| `UGSSFunctionLibrary:UpdateTime(StructTime, Minute, Hours, out OutTime)` | native | Adds minutes or hours to a time value. A deadline helper: its Blueprint callers are events (`Event_Thief_C`, `Event_Bus_C`, `Event_Elvis_C`, ...), `WBP_NextEmployeeTimer_C` and `DemoMapka_C`. Not the clock driver |
| `UGSSEvent` (`GSSEventTime`, `GetCurrenTime` / `SetCurrenTime`, `TickObject`), `Event_BP_C` and its children | native, BP | Random events. Each has its own `FGSSEventTime` and listens to the clock. `AGSSGameState.ActiveEvents` / `GSSEventsTime` (saved) |
| `UShiftsManager` (world subsystem) | native | Employee shifts. `NextShiftStartsCheck(Hour)`, `CheckSetCurrentShift(Hour)`, `NewShiftStarted`, `CurrentShift`. Runs on every hour tick |
| `Event_NewEmployee_C` | BP event | Hour handler `CustomEvent_0(UpdatedTime)`: compares the hour, then `RandomEmployees` (**RNG**: new employee offers). Also rolls when the central shop's level changes |
| `Event_Thief_C` | BP event | Hour handler `CustomEvent`: `RandomIntegerInRange`, distance to the player, `bMagazineEnabled`, `bWarehouseStealingCanActivate`, deadline via `UpdateTime` (**RNG**: thief event) |
| `UTrafficManagerSubsystem`, `AISpawnPoint` (`AISpawnPoint_BP_C`), `StationTrafficMeter_Widget_C` | native, BP | Traffic per hour: the subsystem's `OnTrafficImpactUpdated` delegate (native broadcaster, `UpdateCurrentTrafficImpact` with `GetCurrentHourTrafficImpact`), heard by `AISpawnPoint:OnTrafficImpactUpdated` and the traffic meter (`TrafficSettings:GetSpawnTimeByTrafficImpact`) |
| `ACustomizationHousePart` (`Magazine_window_C`, `Customization_Door_BP_C`, ...) | native, BP | `OnTimeUpdated_Hours(Hours)` on every building part, every hour (lights or night look *(hypothesis)*). Visual only |
| `Decoration_Clock_C` | BP decoration | Cuckoo clock. Hour handler `CustomEvent_0(UpdatedTime)`, then `DecorationBase:ActivateClockCooKoo`. Visual only |
| `Time_Widget_C` | BP widget | HUD clock: `TimeUpdated(FTimeStruct)`, `UpdateDays`, `UpdateHoursAndMinutes`, `UpdateHoursFormat` |
| `UPC_DeliveryStatus` (`WBP_ShopOrder_Animation_C`) | native widget | `CheckForDeliveryStatus(FTimeStruct)` every game minute (`orders.md`) |
| Blueprint hour listeners (bind `OnGameTimeHoursUpdated`) | BP | `Decoration_Clock_C`, `Event_NewEmployee_C`, `Event_Thief_C`, `PC_Employe_C`. Native ones (`ShiftsManager`, building parts, traffic) bind in C++ |
| Blueprint minute listeners (bind `OnGameTimeUpdated`) | BP | State: `Event_Bus_C`, `Event_Denis_C`, `Event_Elvis_C`, `Event_MoneyTransfer_C`, `Event_PromotionActivateParent_C`, `Event_Sandstorm_C`, `Event_SandstormSpawn_C`, `BP_Santa_Sledge_Reindeers_C`. UI: `Time_Widget_C`, `OldClock_animBP_C`, `PC_Employe_C`, `WBP_NextEmployeeTimer_C`, `WBP_OwnedEmployee_C`, `WBP_OwnedEmployee_New_C`, `WBP_ScheduleEmployee_C`, `GSS_ThrowMiniGame_WBP_C`, `WBP_ThrowMinigame_C`. Native: `UEmployeeTask:WorkTime`, `UContractsManager:OnGameTimeUpdated`, `UAuctionsManager:OnGameTimeUpdated`, `ACinemaProjector:OnTimeUpdated`, `ARVCampEmployee:OnTimeUpdated`, `ADLCTradingSystemManager:CooldownsTimer` (many are DLC) |
| `UGlobalEventSubsystem` | native | `OnGamePauseChanged(bPauseEnabled)`, `OnLoanEventTimeRunsOut`, `OnEmployeeWorkTimeIncreased` |
| `GSSPlayerCharacter:SetPauseMenu` / `GetPauseMenu` | native | Opens and closes the pause menu, and with it the world pause (`ui.md`) |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AGSSGameState.TimeStruct` (0x03F8): `Minutes` +0x0, `Hours` +0x4, `Days` +0x8, `TimeOfDay` +0xC | int32 x3, float | **The game clock.** `TimeOfDay` is minutes since midnight (20.287 at 00:20, 94.724 at 01:34) and gains 1.0 per real second; `Hours` / `Minutes` follow from it | native game state tick |
| save `FGameStateSave.TimeStruct` (0x100), `FSavedSlotStruct.GameTime` / `RealTime` | `FTimeStruct`, `FDateTime` | Saved clock; the save slot shows game time and real time | game save |
| `Ultra_Dynamic_Sky_BP_C.Time of Day` (0x2F0), `Internal Time of Day` (0x668), `Day Length` (0x3C8), `Animate Time of Day` (0x3C4) | float, bool | The sky's own clock, in hours x 100 (0-2400): 33.81 at 00:20. It runs at its own pace (about 0.4 game minutes ahead in the probe) | sky tick |
| `AGSSGameState.ActiveEvents`, `GSSEventsTime` (`FGSSEventTime.CurrentTime` / `MaxTime`) | arrays | Per-event timers | event ticks |
| `UShiftsManager.CurrentShift` | `EShiftType` | Current employee shift | `NextShiftStartsCheck` / `CheckSetCurrentShift` on the hour |
| `AGSSGameState.TotalGameSessionTime` (0x0A68) | float | Play time | per frame *(hypothesis)* |
| Deadlines stored as `FTimeStruct` (loans, contracts, cooldowns, traffic events, deliveries) | `FTimeStruct` | Compared against the clock | their own systems |
| `AGSSGameState.bUsing24HTimeFormat` | bool | 12h or 24h display. **Local preference, not synced** | settings |

## Flow

### Measured ticks

| Trace | Hour ticks (s) | Notes |
|---|---|---|
| `customer-visit-angry` | 44.884, 104.887 | **60.003 s apart** |
| `pc-order-and-delivery` | 41.971 | Same sub-second phase as the minute ticks after the pause (23.970, 24.970) |
| `register-checkout` | 28.151 | |
| `close-station-sign` | 27.667 | Station closed from 4.400 to 52.768; the rate doesn't change while closed |
| `trash-throw-into-container` | 2.767 | The only trace where the per-hour listeners aren't muted at the start |
| `midnight-day-rollover` | 39.835 | 00:00 |

### Minute tick (1 real second)

`PC_DeliveryStatus:CheckForDeliveryStatus` (N) runs each second while the delivery widget exists, then `GSSGameState_BP_C:DeliveryStatus`, `Delivery Status Old`, `GameManagerLibrary:GetAIManager`. Its `FTimeStruct` parameter matches `OnGameTimeUpdated`, so it is very likely bound to it *(hypothesis)*. The other minute listeners are in Classes.

### Hour tick

Full list from `trash-throw-into-container` (2.767), all in one frame:
1. (caller muted) `AISpawnPoint:OnTrafficImpactUpdated` on each spawn point, then `StationTrafficMeter_Widget_C:UpdateTrafficMeter`, `BiomsFunctionLibrary:GetGSSWorldSettings`, `TrafficSettings:GetSpawnTimeByTrafficImpact`. Both are `UTrafficManagerSubsystem.OnTrafficImpactUpdated` listeners; the broadcast is native.
2. `CustomizationHousePart:OnTimeUpdated_Hours` on 15 building parts, after which it is muted (>15 calls).
3. `Decoration_Clock_C:CustomEvent_0` (cuckoo clock).
4. `ShiftsManager:NextShiftStartsCheck` (N).
5. `Event_NewEmployee_C:CustomEvent_0` (and `Event_Thief_C:CustomEvent` in the other saves).

The handlers' parameters (`Hour`, `UpdatedTime`, `Hours`) are all `int32`, matching `OnGameTimeHoursUpdated`: one broadcast, listeners in bind order *(hypothesis)*.

### Midnight (00:00)

From `midnight-day-rollover` (39.835), one frame:
1. `ShiftsManager:NextShiftStartsCheck` (N).
2. `Event_Thief_C:CustomEvent` (S).
3. `Event_NewEmployee_C:CustomEvent_0` (S), then **`RandomEmployees`** (S), `GSSFunctionLibrary:FiltrBySubClass` (N). In the six other hour ticks traced, `CustomEvent_0` returns without calling it; its ubergraph compares the hour (`EqualEqual_IntInt`) first.
4. `Ultra_Dynamic_Sky_BP_C:Midnight` (S). The sky's own ubergraph calls it when its time wraps; the nesting under `RandomEmployees` is a tracer artefact.

Nothing else follows in the remaining 5 s. 109 functions were baseline-muted in this trace, but the Blueprint hour listeners are only the four in Classes, and DLC mails (`Gas_Station_1_BP_C:CheckDLCMails`) are checked from the game state's ubergraph, not on the hour. The autosave is a game mode timer (`AGSS2GameMode.TimeToAutoSave`, `save.md`).

### Day end: nothing to sync beyond the clock

There is no end-of-day summary, day transition, sleep or time skip in the base game. Checked:
- **Natives (`GSS2.hpp`):** no day, night, sleep or skip delegate or UFunction. The only "day" names are `FTimeStruct.Days`, the economy charts (`FEconomyDayInfo.Day`, `UEconomyTrackingSubsystem:GetTotalYieldOfSelectedDays` and friends, keyed by the day when a sale or order is recorded), buy-price lookups (`GetProductBuyPrice` / `GetFuelBuyPrice` with `DayOffset`), passive income from other maps (`FSavedPassiveIncome.DayNumber`, shown by `UPassiveIncomePopup` from the level teleporter), and data-asset settings (`UTrafficSettings.MinDaysBetweenEvents`, contract durations). None of them runs on a day change. The "summary" structs (`FRvSummaryData`, `URVBookingManager:CollectSummaryData` / `ClaimSummary`) are per-guest summaries of the RV camp DLC, not a daily one.
- **Bytecode:** no Blueprint function named for sleep, summary, new day or day end (the only "summary" names are `Lottery_WBP_C` totals). `TimeStruct.Days` is read by `Time_Widget_C:UpdateDays` (HUD), the event timers (`Event_*`, `PlayerCharacter_BP_C:Set Event to Start`), the ubergraphs of `GSSPlayerController_BP_C` and `PlayerCharacter_BP_C`, the traffic widgets and the save slot. All are reads; nothing writes it or reacts to it changing.
- **Object dump:** the bed (`/Game/Assets/Environment/Props/Bed/Old_Bed01_v01_SM`) is a static mesh with no Blueprint. `DE_Skippable_C` and `WBP_SequenceSkip_C` skip event cutscenes, not time.
- **Stats:** `UStatKeeper.Stats` (`FGSSStatHolder`) are lifetime totals with no daily reset (`quests.md`, `money.md`).

So the day number in `TimeSync` covers the day change. The HUD day counter updates on each machine from its own clock. The day-keyed economy charts and the lifetime stats belong to the money and stats sync, not to the clock.

### Pause menu

`pc-order-and-delivery`, 21.473: `GSS_NewHud:OnEscapeDown`, `PlayerCharacter_BP_C:OnEscapeClicked`, save screen widgets, `GSSPlayerCharacter:SetPauseMenu`. Then **nothing runs for 1.8 s**. At 23.287 `SetPauseMenu` runs again and the widgets are destroyed. The minute tick resumes 0.683 s later. The world is really paused, not just the UI. The PC, the map and other menus don't pause (per the player).

### Closing the station (related)

`close-station-sign`, 4.400: `OpenGasStation_C:SimpleInteraction`, `Item:SimpleInteraction`, `InteractableBuilding:OpenCloseBuilding` (N), `OpenGasStation_C:SpecialOpenCloseEvent` (S), then `InteractableBuilding:GetIsBuildingOpen`, `GSS_PlayerOverlay:GasSignOpenClose`, **`GSSGameState:SendAllNpcsHome`** (every customer gets a `GoToHome_C` task), `OpenGasStation_Logo_C:CloseLogo`; then `ChunchumanchuSubsystem:OnCloseOpenGasStation`. Reopening (52.768) is the same without `SendAllNpcsHome`, with `OpenLogo`. Open/closed state belongs in `building.md`; it is listed here because the sky binds `OnGastStationOpened`.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| Read `AGSSGameState.TimeStruct` and the sky's two time fields each game-thread tick | poll (host) | **Shipped (`ClockShare`):** when the minute changes, send `TimeSync`. No hook on the native driver is needed |
| Write `AGSSGameState.TimeStruct` (all four fields) + `Ultra_Dynamic_Sky_BP_C.Time of Day` / `Internal Time of Day` | apply (client) | **Shipped:** only when the local clock is 2 or more game minutes off. An hour change on write runs the hour handlers, so the client rules below must be on |
| `ShiftsManager:NextShiftStartsCheck` (N), `Event_NewEmployee_C:CustomEvent_0`, `Event_Thief_C:CustomEvent` | pre (client) | **Shipped (`ClientAuthority` rules):** block. Shifts, employee offers and thieves are host-only |
| `ShiftsManager:CheckSetCurrentShift` (N) | pre (client) | Block once shifts sync (`workers.md`); mirror `UShiftsManager.CurrentShift` with the field mirror |
| Minute listeners that change state: `Event_Bus_C`, `Event_Denis_C`, `Event_Elvis_C`, `Event_PromotionActivateParent_C`, `Event_Sandstorm_C`, `Event_SandstormSpawn_C`, `Event_MoneyTransfer_C`, `UGSSEvent:TickObject` | pre (client) | Block once events sync (`quests.md`). Their results come through the events' own sync (spawn sync, field mirror of `GSSEventsTime`) |
| `AISpawnPoint:OnTrafficImpactUpdated` (N) | none | Client spawners are already inert (`customers.md`) |
| `UContractsManager:OnGameTimeUpdated`, `UAuctionsManager:OnGameTimeUpdated`, `UEmployeeTask:WorkTime`, `UEmployeeShift:TryToPaySalary` | pre (client) | Block when those systems sync. All native and called from C++, so the hooks may not fire (`workers.md`) |
| `Time_Widget_C:TimeUpdated`, `Decoration_Clock_C:CustomEvent_0`, `CustomizationHousePart:OnTimeUpdated_Hours`, `Light_Base_C:GameTimeUpdate`, `Ultra_Dynamic_Sky_BP_C:Midnight`, `PC_DeliveryStatus:CheckForDeliveryStatus` | none | Visual or read-only. Let them run on every machine |
| `GSSPlayerCharacter:SetPauseMenu` (N) | post | **Shipped (`PauseGuard`):** after the menu opens, undo `GameplayStatics:SetGamePaused` and reset the global time dilation; a per-frame check catches pauses the hook can't see |
| `InteractableBuilding:OpenCloseBuilding` (N) | pre (client) / post (host) | Station open/close: a client sends a request; the host runs it (including `SendAllNpcsHome`) and broadcasts the state (`building.md`) |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Game clock (`Days`, `Hours`, `Minutes`, `TimeOfDay`) | **host** | Run locally at the same rate; snap to `TimeSync` when 2+ minutes off (shipped) |
| Sky position | follows the clock on each machine | Snap `Time of Day` and `Internal Time of Day` with `TimeStruct` (shipped) |
| Hour-tick side effects (shift change, employee offers, thief and other events, traffic spawn timing, wages) | **host** (host RNG) | Suppress; receive results through each system's sync |
| Minute-tick side effects (deliveries, contracts, event timers, deadlines) | **host** | Suppress the state changes; UI reads stay local |
| Day rollover and day-based values (buy prices `GetProductBuyPrice(Curve, DayOffset)`, `GetFuelBuyPrice`, daily economy) | **host** (the day number comes with `TimeSync`) | Read locally once the day matches |
| Pause | nobody: a session never pauses the world | The menu opens without pausing (shipped) |
| 12h/24h display (`bUsing24HTimeFormat`) | each player | Local setting |

## Sync design (draft)

### Implemented: clock (protocol 4, `game/economy/ClockShare`)

- **Host:** reads `AGSSGameState.TimeStruct` every tick. When the minute changes, it broadcasts `TimeSync`: the four `TimeStruct` fields, plus the sky's `Time of Day` and `Internal Time of Day`, copied raw. It also sends `TimeSync` to every player that joins.
- **Client:** keeps its own clock running. It only writes the host values (`TimeStruct` and both sky fields) when its clock is 2 or more game minutes off (`core::ClockSync`), so small drift never repeats or skips an hour tick. If a snap is needed again within 10 s, it logs once that something else keeps driving the clock.
- **Hour-tick work** (`ShiftsManager:NextShiftStartsCheck`, `Event_NewEmployee_C:CustomEvent_0`, `Event_Thief_C:CustomEvent`) is in the client suppression rules, so it only runs on the host while `ShareCustomers` is on, the default since 2026-12-02 (ADR 0002).
- `[Sharing] ShareTime` (default on) turns it off.

### Implemented: no world pause (`game/ui/PauseGuard`)

- While a session is up, a post hook on `GSSPlayerCharacter:SetPauseMenu` calls `GameplayStatics:SetGamePaused(false)` if the world is paused, and resets the global time dilation to 1 while the menu is open. A per-frame check does the same for pauses the hook can't see (photo mode, native callers).
- Host and clients alike, so the host's ESC menu no longer freezes everyone. `[Game] KeepPlayingWhenPaused` (default on) turns it off.

### Message

| Message | Dir | Channel | Fields |
|---|---|---|---|
| TimeSync (40) | host to all | reliable, once per game minute (1 Hz), and on join | `u32 days`, `u8 hours` (<24), `u8 minutes` (<60), `f32 timeOfDay`, `f32 skyTime`, `f32 skyInternalTime` |

No separate hour or midnight message is needed: the client clock crosses the hour itself, and the day number is in `TimeSync`.

### Next steps

- Field mirror of `UShiftsManager.CurrentShift` and `AGSSGameState.GSSEventsTime` once shifts and events sync, with the matching client rules above.
- Deadlines (`FTimeStruct` fields of loans, contracts, deliveries) ride with their own systems' state; no clock change is needed.

## Open questions / next traces

- [x] **Who advances `TimeStruct`?** Native code on `AGSSGameState`. No Blueprint writes it (bytecode: every touch is a read, and `GSSGameState_BP_C:ReceiveTick` doesn't touch it), and there is no setter UFunction. CoopProbe: `TimeOfDay` gains 1.0 per real second and `Hours` / `Minutes` are rebuilt from it; the sky does not drive it.
- [x] **Does writing `TimeStruct` fire the hour delegate and move the sky?** CoopProbe wrote `Hours` +3 alone: the sky didn't move, `Hours` snapped back within a second, and the hour handlers fired at least three times in 130 ms. So a write must keep `TimeOfDay` consistent, the sky needs its own write, and an hour change on a client runs hourly logic unless it is suppressed. `ClockShare` does all three.
- [x] **Does a write to `TimeStruct` stick?** Yes, when all four fields are written. In the first two-instance test the client snapped once (day 9 00:54 to 00:51) and stayed in step with no repeat snap.
- [x] **What scale does `TimeOfDay` use?** Minutes since midnight, 0 to 1440 (probe: 20.287 at 00:20, 94.724 at 01:34). The sky uses hours x 100.
- [x] Is the rate constant at night, and is there any sleep or skip? Per the player: same speed at night, and no skip of any kind.
- [x] **Which per-hour handlers run?** Blueprint listeners of `OnGameTimeHoursUpdated` are `Decoration_Clock_C`, `Event_NewEmployee_C`, `Event_Thief_C` and `PC_Employe_C` (bytecode); the native ones are the shift manager, building parts and traffic.
- [x] **What calls `AISpawnPoint:OnTrafficImpactUpdated` on the hour?** The native `UTrafficManagerSubsystem.OnTrafficImpactUpdated` broadcast. `UpdateCurrentTrafficImpact` (which includes `GetCurrentHourTrafficImpact`) has no Blueprint caller on the hour, so the hourly recompute is native *(hypothesis for the exact trigger)*.
- [x] **Is `RandomEmployees` daily?** Yes: `Event_NewEmployee_C` compares the hour before calling it, and only the midnight tick called it. It also rolls when the central shop's level changes. It also rolls at every load from `InitializeEvent`, which clients don't block yet (`workers.md`).
- [x] **What is the real pause call, and can the menu open without it?** `PauseGuard` answers it in practice: undoing `SetGamePaused` and the time dilation after `SetPauseMenu` keeps the menu and the world running (`ui.md` ranks the options).
- [x] Does anything run at day start that wasn't traced (mail, quests, trading boosts, autosave)? Not from Blueprint: the hour listeners above are all there is, DLC mails are checked from the game state's ubergraph, and the autosave is a game mode timer (`save.md`). Native listeners are covered by the host-only plan.
- [x] Is there an end-of-day summary, daily reset, sleep or skip to sync? No (see "Day end" under Flow). The day number rides in `TimeSync`.
- [ ] **Trace: midnight with `Days`.** Host and client in a session at 23:58. Watch both GSSCoop logs (`ExtraLogging=on`) for `clock corrected to` around 00:00, and read `TimeStruct` every frame with CoopProbe watch (Ctrl+F6) on the host from 23:59:58 to 00:00:02. Answers whether `Hours` wraps a frame before `Days` goes up. If so, the host can send `day N 00:00` once, and a client that already counted to day N+1 snaps a whole day back, running the hour handlers again; `ClockSync` would then need to treat a one-day gap at 00:00 as no change.
- [ ] **Trace: minute delegate on write.** CoopProbe time test (Ctrl+F8) with the fixed `Time_Widget_C:TimeUpdated` hook. Answers whether a `TimeStruct` write fires `OnGameTimeUpdated` at once or waits for the next native tick. Low priority: `ClockShare` snaps rarely and the HUD catches up within a second either way.

### Deferred

- When wages are paid (`UEmployeeShift:TryToPaySalary`): tracked as "Trace: wages" in `workers.md` and `money.md`.
- Parameter logs for `RandomEmployees` and `Event_Thief_C:CustomEvent`: both are host-only now, so their exact odds don't matter to co-op.
- `TotalGameSessionTime`: play time per machine; nothing reads it across players.

## Sources

- Traces (`research/traces/`):
  - `2026-12-01_midnight-day-rollover.log`: midnight at 39.835 (lines ~1003-1008); spawns go on at 42.602; 109 functions baseline-muted
  - `2026-12-01_trash-throw-into-container.log`: full hour-tick listener list at 2.767 (lines ~62-85)
  - `2026-12-01_customer-visit-angry.log`: hour ticks at 44.884 and 104.887 (60 s)
  - `2026-12-01_pc-order-and-delivery.log`: minute ticks (`CheckForDeliveryStatus`) at 1 Hz from 5.153; pause menu at 21.473-23.287; hour tick at 41.971
  - `2026-12-01_close-station-sign.log`: close at 4.400, reopen at 52.768, hour tick at 27.667
  - `2026-12-01_register-checkout.log`: hour tick at 28.151
- Probe: `research/probe/2026-12-01_reads_probe-client.log` (clock reads at 20:46:26, time test at 20:47:40)
- Bytecode (`research/dumps/build-22000268-full/bytecode/`): `Ultra_Dynamic_Sky_BP_C`, `GSSGameState_BP_C`, `Event_NewEmployee_C`, `Event_Thief_C`, `Decoration_Clock_C`, `Time_Widget_C`, `Light_Base_C`, `Gas_Station_1_BP_C`, `PC_DecorationBase_WBP_C`; all files that touch `GSSGameState.TimeStruct`, `OnGameTimeUpdated` or `OnGameTimeHoursUpdated`, or call `GSSFunctionLibrary:UpdateTime`
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`):
  - `GSS2.hpp`: `FTimeStruct`, `AGSSGameState`, `UGSSFunctionLibrary:UpdateTime`, `UGSSEvent`, `FGSSEventTime`, `UShiftsManager`, `ACustomizationHousePart`, `UPC_DeliveryStatus`, `UGlobalEventSubsystem`, `UTrafficManagerSubsystem`, `UContractsManager`, `UAuctionsManager`, `UEmployeeTask`, `UEmployeeShift`, `FLoan`, `FGameStateSave`, `FSavedSlotStruct`, `AGSS2GameMode`
  - BP headers: `Ultra_Dynamic_Sky_BP.hpp`, `Time_Widget.hpp`, `Event_NewEmployee.hpp`, `Decoration_Clock.hpp`, `Event_MoneyTransfer.hpp`, `OldClock_animBP.hpp`, `Light_Base.hpp`, `GSSGameState_BP.hpp`
- Code: `mod/GSSCoop/src/game/economy/ClockShare.cpp`, `core/sync/ClockSync.cpp`, `game/ui/PauseGuard.cpp`, `game/customers/ClientAuthority.cpp`
- Related docs: `money.md`, `customers.md`, `orders.md`, `fuel.md`, `workers.md`, `quests.md`, `building.md`, `save.md`, `ui.md`
