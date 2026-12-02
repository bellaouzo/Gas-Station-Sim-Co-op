# Time of day

> **Status:** draft (ticks and rate measured; the clock driver is not found yet).
> **Sources:** `research/traces/2026-12-01_midnight-day-rollover.log`, `2026-12-01_trash-throw-into-container.log`, `2026-12-01_close-station-sign.log`, `2026-12-01_register-checkout.log`, `2026-12-01_customer-visit-angry.log`, `2026-12-01_pc-order-and-delivery.log`, dump build `research/dumps/build-22000268`.

## Summary

Covers the game clock (day, hour, minute), the sky that follows it, everything that runs on a minute or hour tick, midnight, and the pause menu.
In co-op every machine must show the same time, and the work done on each tick must happen once. Many of the tick handlers roll dice (new employee offers, thief events, traffic) or change shared state (shifts, deliveries, deadlines). So **the host owns the clock and broadcasts it. Clients show it, and their own tick side effects are suppressed.**

Key findings:
- **One game minute = 1.0 real second, so one game hour = 60 s.** Hour ticks in `customer-visit-angry` are 60.003 s apart (44.884 → 104.887). `PC_DeliveryStatus:CheckForDeliveryStatus(FTimeStruct)` runs exactly once a second (5.153, 6.154, ... 21.156) in `pc-order-and-delivery`. At that rate a full day takes 24 real minutes *(hypothesis: the rate stays the same at night)*.
- **The pause menu stops the clock.** In `pc-order-and-delivery` the minute tick stops while the menu is open (`GSSPlayerCharacter:SetPauseMenu` at 21.473 and 23.287). It resumes exactly where it left off: 0.317 s of the minute had passed before the pause and 0.683 s are left after it (23.287 + 0.683 = 23.970). So the clock runs on paused-world game time.
- **Midnight is not a game event.** At 00:00 (`midnight-day-rollover`, 39.835) the frame holds only the normal hour-tick handlers plus `Ultra_Dynamic_Sky_BP_C:Midnight`. There's no daily summary, no save, no economy or price call, and customers keep spawning (`AIManager:TrySpawnVehicle` at 42.602). The day number just goes up *(hypothesis: in the same muted tick)*. Day-based code (buy-price curves, daily economy charts) reads the day when it needs it.
- **Closing the station doesn't speed up time.** The sign was closed from 4.400 to 52.768 in `close-station-sign`, with exactly one hour tick (27.667) in between, so an hour lasted at least 24 s even while closed. This fits 60 s.
- **Who advances the clock is not visible.** No traced UFunction writes `AGSSGameState.TimeStruct`. There's no time-speed field in `GSS2.hpp`. The per-frame candidates are muted or native (see Open questions).

## Classes

| Class | Kind | Role |
|---|---|---|
| `FTimeStruct {Minutes, Hours, Days, TimeOfDay}` | struct (0x10) | The game's time value. Also used for every deadline: loans (`FLoan.TimeToPayBack`), events (`FGSSEventTime.CurrentTime` / `MaxTime`), contracts (`TimeLeft`), pay cooldowns, traffic events (`CurrentTrafficEventStartTime`), renown changes |
| `AGSSGameState` → `GSSGameState_BP_AiManger_C` | native → BP | **Holds the clock**: `TimeStruct` (0x03F8). Delegates `OnGameTimeUpdated(FTimeStruct)` (0x0A70, every game minute *(hypothesis)*) and `OnGameTimeHoursUpdated(int32)` (0x0AB0, every hour). `TotalGameSessionTime` (0x0A68), `bUsing24HTimeFormat` (local setting). Station open state: `bGasStationEnabled`, `OnGastStationOpened`, `OnCloseOpenGasStation`. BP `GSSGameState_BP_C:ReceiveTick` exists (muted) |
| `Ultra_Dynamic_Sky_BP_C` (`/Game/UltraDynamicSky/Blueprints/Ultra_Dynamic_Sky_BP`) | BP (marketplace sky) | Sun, moon, lighting. Own clock fields `Time of Day`, `Internal Time of Day`, `Day Length`, `Animate Time of Day`, `Dawn Time` / `Dusk Time`; `GameStateCodeRef` (a game state pointer); `ReceiveTick`; `Midnight`; delegates `Sunrise` / `Sunset`; binds `OnGastStationOpened`. Either it follows the game state's time or it drives it *(open)* |
| `UGSSFunctionLibrary:UpdateTime(StructTime, Minute, Hours, out OutTime)` | native | Adds minutes or hours to a time value. Probably a helper for deadlines, not the clock driver *(hypothesis)*; never seen in a trace |
| `UGSSEvent` (`GSSEventTime`, `GetCurrenTime` / `SetCurrenTime`, `TickObject`) → `Event_BP_C` → `Event_NewEmployee_C`, `Event_Thief_C`, `Event_MoneyTransfer_C`, ... | native → BP | Random events. Each has its own `FGSSEventTime` and listens to the clock. `AGSSGameState.ActiveEvents` / `GSSEventsTime` (saved) |
| `UShiftsManager` (world subsystem) | native | Employee shifts. `NextShiftStartsCheck(Hour)`, `CheckSetCurrentShift(Hour)`, `NewShiftStarted`, `CurrentShift`. Runs on every hour tick |
| `Event_NewEmployee_C` (`/Game/Blueprints/Events/Events/`) | BP event | Hour handler `CustomEvent_0(UpdatedTime)` → `RandomEmployees` (**RNG**: new employee offers) |
| `Event_Thief_C` (`/Game/Blueprints/Events/Events/Event_Thief`) | BP event | Hour handler `CustomEvent`. Probably rolls a thief event *(hypothesis; no header dumped)* |
| `ACustomizationHousePart` (`Magazine_window_C`, `Customization_Door_BP_C`, ...) | native → BP | `OnTimeUpdated_Hours(Hours)` on every building part, every hour (lights or night look *(hypothesis)*). Visual only |
| `Decoration_Clock_C` | BP decoration | Cuckoo clock. Hour handler `CustomEvent_0(UpdatedTime)` → `ActivateClockCooKoo` *(hypothesis)*. Visual only |
| `AISpawnPoint` (`AISpawnPoint_BP_C`), `UTrafficManagerSubsystem`, `StationTrafficMeter_Widget_C` | native / BP | On the hour, `AISpawnPoint:OnTrafficImpactUpdated` and `StationTrafficMeter_Widget_C:UpdateTrafficMeter` → `TrafficSettings:GetSpawnTimeByTrafficImpact`: spawn timing changes with the hour (the caller is muted) |
| `Time_Widget_C` | BP widget | HUD clock: `TimeUpdated(FTimeStruct)`, `UpdateDays`, `UpdateHoursAndMinutes`, `UpdateHoursFormat` |
| `UPC_DeliveryStatus` (`WBP_ShopOrder_Animation_C`) | native widget | `CheckForDeliveryStatus(FTimeStruct)` every game minute (see `orders.md`) |
| Other minute listeners (header only) | mixed | `OldClock_animBP_C:timeANimationCLock`, `Light_Base_C:GameTimeUpdate`, `Event_MoneyTransfer_C:CustomEvent_0`, `UEmployeeTask:WorkTime`, `UContractsManager:OnGameTimeUpdated`, `UAuctionsManager:OnGameTimeUpdated`, `ACinemaProjector:OnTimeUpdated`, `ARVCampEmployee:OnTimeUpdated`, `ADLCTradingSystemManager:CooldownsTimer` (many are DLC) |
| `UGlobalEventSubsystem` | native | `OnGamePauseChanged(bPauseEnabled)`, `OnLoanEventTimeRunsOut`, `OnEmployeeWorkTimeIncreased` |
| `GSSPlayerCharacter:SetPauseMenu` | native | Opens and closes the pause menu (and with it the world pause) |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AGSSGameState.TimeStruct` (0x03F8): `Minutes` +0x0, `Hours` +0x4, `Days` +0x8, `TimeOfDay` +0xC | int32 ×3, float | **The game clock** | every game minute (1 real s), by an unseen driver |
| save `FGameStateSave.TimeStruct` (0x100), `FSavedSlotStruct.GameTime` / `RealTime` | `FTimeStruct`, `FDateTime` | Saved clock; the save slot shows game time and real time | game save |
| `Ultra_Dynamic_Sky_BP_C.Time of Day` (0x2F0), `Internal Time of Day` (0x668), `Day Length` (0x3C8), `Animate Time of Day` (0x3C4) | float, bool | The sky's own clock and speed, in hours x 100 (0-2400): 162.2 at 01:37. `TimeStruct.TimeOfDay` is minutes since midnight instead (97.3 at 01:37). They advance separately | sky tick |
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
| `close-station-sign` | 27.667 | Station closed from 4.400 to 52.768 |
| `trash-throw-into-container` | 2.767 | The only trace where the per-hour listeners aren't muted at the start |
| `midnight-day-rollover` | 39.835 | 00:00 |

### Minute tick (1 real second)

`PC_DeliveryStatus:CheckForDeliveryStatus` (N) runs each second while the delivery widget exists → `GSSGameState_BP_C:DeliveryStatus` → `Delivery Status Old` → `GameManagerLibrary:GetAIManager`. Its `FTimeStruct` parameter matches `OnGameTimeUpdated`, so it is very likely bound to it *(hypothesis)*. Other minute listeners (`Time_Widget_C:TimeUpdated`, ...) are baseline-muted or not present in these saves.

### Hour tick

Full list from `trash-throw-into-container` (2.767), all in one frame:
1. (caller muted) `AISpawnPoint:OnTrafficImpactUpdated` on each spawn point, then `StationTrafficMeter_Widget_C:UpdateTrafficMeter` → `BiomsFunctionLibrary:GetGSSWorldSettings`, `TrafficSettings:GetSpawnTimeByTrafficImpact`. These are logged one level deep, so a muted function called them, probably an hour handler in `UTrafficManagerSubsystem` *(hypothesis)*.
2. `CustomizationHousePart:OnTimeUpdated_Hours` on 15 building parts, after which it is muted (>15 calls).
3. `Decoration_Clock_C:CustomEvent_0` (cuckoo clock).
4. `ShiftsManager:NextShiftStartsCheck` (N).
5. `Event_NewEmployee_C:CustomEvent_0` (and `Event_Thief_C:CustomEvent` in the other saves).

In the other traces only `NextShiftStartsCheck`, `Event_Thief_C:CustomEvent` and `Event_NewEmployee_C:CustomEvent_0` are visible; the rest are baseline-muted. `register-checkout` (28.151) also shows `OnTimeUpdated_Hours`. The handlers' parameters (`Hour`, `UpdatedTime`, `Hours`) are all `int32`, which matches `OnGameTimeHoursUpdated` *(hypothesis: one broadcast, listeners in bind order)*.

### Midnight (00:00)

From `midnight-day-rollover` (39.835), one frame:
1. `ShiftsManager:NextShiftStartsCheck` (N).
2. `Event_Thief_C:CustomEvent` (S).
3. `Event_NewEmployee_C:CustomEvent_0` (S) → **`RandomEmployees`** (S) → `GSSFunctionLibrary:FiltrBySubClass` (N). In the six other hour ticks traced, `CustomEvent_0` returns without calling it, so the new-employee roll is probably daily, at midnight *(hypothesis)*.
4. `Ultra_Dynamic_Sky_BP_C:Midnight` (S). It's logged one level deep, right after `RandomEmployees`. The real caller is likely the sky's muted `ReceiveTick` noticing that its time wrapped, and the nesting is a tracer artefact *(hypothesis)*.

Nothing else follows: no economy, save, price, mail or quest call in the remaining 5 s. **109 functions were baseline-muted in this trace**, so muted per-hour work (traffic, building parts) may also have run here.

### Pause menu

`pc-order-and-delivery`, 21.473: `GSS_NewHud:OnEscapeDown` → `PlayerCharacter_BP_C:OnEscapeClicked` → save screen widgets → `GSSPlayerCharacter:SetPauseMenu`. Then **nothing runs for 1.8 s**. At 23.287 `SetPauseMenu` runs again and the widgets are destroyed. The minute tick resumes 0.683 s later. The world is really paused, not just the UI.

### Closing the station (related)

`close-station-sign`, 4.400: `OpenGasStation_C:SimpleInteraction` → `Item:SimpleInteraction` → `InteractableBuilding:OpenCloseBuilding` (N) → `OpenGasStation_C:SpecialOpenCloseEvent` (S) → `InteractableBuilding:GetIsBuildingOpen`, `GSS_PlayerOverlay:GasSignOpenClose`, **`GSSGameState:SendAllNpcsHome`** (every customer gets a `GoToHome_C` task), `OpenGasStation_Logo_C:CloseLogo`; then `ChunchumanchuSubsystem:OnCloseOpenGasStation`. Reopening (52.768) is the same without `SendAllNpcsHome`, with `OpenLogo`. The clock keeps its normal rate. Open/closed state belongs in the building doc; it is listed here because the sky binds `OnGastStationOpened`.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| Read `AGSSGameState.TimeStruct` each game-thread tick | poll (host) | When `Minutes` changes, send `TimeSync`. No UFunction hook is needed and the tick driver doesn't need to be found first |
| Write `AGSSGameState.TimeStruct` + `Ultra_Dynamic_Sky_BP_C.Time of Day` | apply (client) | On `TimeSync`, if the local clock is more than ~2 game minutes off, snap both fields; otherwise leave it, because the local clock runs at the same rate. Whether a write fires the delegates is open |
| `ShiftsManager:NextShiftStartsCheck`, `CheckSetCurrentShift` (N) | pre (client) | Block. Shifts and employees are host-only |
| `Event_NewEmployee_C:CustomEvent_0` / `RandomEmployees`, `Event_Thief_C:CustomEvent`, `UGSSEvent:TickObject`, `Event_MoneyTransfer_C:CustomEvent_0` | pre (client) | Block. Random events are host RNG; their results are replicated by their own systems (employees, events doc) |
| `AISpawnPoint:OnTrafficImpactUpdated` (N) | pre (client) | Block or ignore. Client spawners are inert (`customers.md`) |
| `UContractsManager:OnGameTimeUpdated`, `UAuctionsManager:OnGameTimeUpdated`, `UEmployeeTask:WorkTime`, `UEmployeeShift:TryToPaySalary` | pre (client) | Block. They change shared state on a timer (DLC systems later) |
| `Time_Widget_C:TimeUpdated`, `Decoration_Clock_C:CustomEvent_0`, `CustomizationHousePart:OnTimeUpdated_Hours`, `Light_Base_C:GameTimeUpdate`, `Ultra_Dynamic_Sky_BP_C:Midnight`, `PC_DeliveryStatus:CheckForDeliveryStatus` | none | Visual or read-only. Let them run on every machine |
| `GSSPlayerCharacter:SetPauseMenu` (N) | pre | **Co-op:** keep the menu, but don't pause the world on any machine. A client pause would freeze its local copy; a host pause would freeze everyone. The actual pause call is unknown (`SetGamePaused` or time dilation *(hypothesis)*); `UGlobalEventSubsystem.OnGamePauseChanged` may point to it |
| `InteractableBuilding:OpenCloseBuilding` (N) | pre (client) / post (host) | Station open/close: a client sends a request; the host runs it (including `SendAllNpcsHome`) and broadcasts the state (building doc) |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Game clock (`Days`, `Hours`, `Minutes`, `TimeOfDay`) | **host** | Run locally at the same rate; correct from `TimeSync` |
| Sky position | follows the clock on each machine | Snap `Time of Day` together with `TimeStruct` |
| Hour-tick side effects (shift change, employee offers, thief and other events, traffic spawn timing, wages) | **host** (host RNG) | Suppress; receive results through each system's messages |
| Minute-tick side effects (deliveries, contracts, event timers, deadlines) | **host** | Suppress the state changes; UI reads stay local |
| Day rollover and day-based values (buy prices `GetProductBuyPrice(Curve, DayOffset)`, `GetFuelBuyPrice`, daily economy) | **host** (the day number comes with `TimeSync`) | Read locally once the day matches |
| Pause | nobody: co-op never pauses the world | The menu opens without pausing |
| 12h/24h display (`bUsing24HTimeFormat`) | each player | Local setting |

## Sync design (draft)

### Implemented (protocol 4, `game/economy/ClockShare`)

- **Host:** reads `AGSSGameState.TimeStruct` every tick. When the minute changes, it broadcasts `TimeSync`: the four `TimeStruct` fields, plus the sky's `Time of Day` and `Internal Time of Day`, copied raw so the `TimeOfDay` scale doesn't matter. It also sends `TimeSync` to every player that joins.
- **Client:** keeps its own clock running. It only writes the host values (`TimeStruct` and both sky fields) when its clock is 2 or more game minutes off, so small drift never repeats or skips an hour tick. If a snap is needed again within 10 s, it logs once that something else keeps driving the clock.
- **Hour-tick work** (`ShiftsManager:NextShiftStartsCheck`, `Event_NewEmployee_C:CustomEvent_0`, `Event_Thief_C:CustomEvent`) is in the client suppression rules, so it only runs on the host when `SuppressClientLogic` is 1, the default since 2026-12-02 (ADR 0002).
- `[Features] SyncTime` (default 1) turns it off.
- **The host's pause menu** stops its clock but not the client's. The client gets snapped back as soon as the host resumes and is 2 minutes behind. Not pausing the world in co-op is still to do.

From the player (2026-12-01): the clock keeps running on the PC screen, the map and other menus; only the ESC pause menu stops it. There is no sleep or time skip, and nights run at the same speed as days.

### Message

| Message | Dir | Channel | Fields |
|---|---|---|---|
| TimeSync | H→all | unreliable-sequenced, once per game minute (1 Hz), plus reliable on join | `u32 days`, `u8 hours`, `u8 minutes`, `f32 timeOfDay`, `f64 hostTime` (the `PlayerTransform` clock, to age the sample) |

No separate hour or midnight message is needed: the client clock crosses the hour itself, and the day number is in `TimeSync`. A client snaps only on a large error, which avoids double or missed hour ticks on the visual listeners.

## Open questions / next traces

- [ ] **Who advances `TimeStruct`?** Candidates: native `AGSSGameState` tick, `GSSGameState_BP_C:ReceiveTick`, `Ultra_Dynamic_Sky_BP_C:ReceiveTick` (has `Animate Time of Day` and `Day Length`). Re-trace one minute with the baseline mute off for these, or watch `TimeStruct` and the sky's `Time of Day` every frame with CoopProbe. If the sky drives the clock, a client could freeze it with `Animate Time of Day = false` and just apply host values. *Partly answered (CoopProbe):* `TimeOfDay` is the driven value. It gains 1.0 per real second, and `Hours`/`Minutes` are rebuilt from it. The sky does not drive it: a `TimeStruct` write left the sky alone, and the sky kept its own pace (about 0.4 game minutes ahead). What ticks `TimeOfDay` is still unseen.
- [x] **Does writing `TimeStruct` fire the time delegates and move the sky?** CoopProbe wrote `Hours` +3 alone, leaving `TimeOfDay`. The sky didn't move. `Hours` snapped back within a second, because `Hours`/`Minutes` are rebuilt from `TimeOfDay`. The hour handlers (`NextShiftStartsCheck`, `Event_Thief_C:CustomEvent`, `Event_NewEmployee_C:CustomEvent_0`) fired at least three times in 130 ms before the tracer muted them. So a write must keep `TimeOfDay` consistent, the sky needs its own write, and an hour change on a client runs hourly game logic unless it is suppressed. Whether the per-minute `OnGameTimeUpdated` fires is still open: the HUD hook path was wrong, fixed for the next run (Ctrl+F8).
- [x] **Does a write to `TimeStruct` stick?** Yes, when all four fields are written. In the first two-instance test the client snapped once (day 9 00:54 to 00:51) and stayed in step with no repeat snap, so whatever advances the clock counts on from the stored value.
- [ ] **Does writing `TimeStruct` fire `OnGameTimeUpdated` / `OnGameTimeHoursUpdated`, and does the sky follow?** Test with CoopProbe: set `Hours` to 23 and watch `Time_Widget_C` and the sky.
- [ ] What scale does `TimeOfDay` use (0-24, 0-2400 like the sky, 0-1)? Does `Days` change in the midnight frame?
- [x] Is the rate constant at night, and is there any sleep or skip? Per the player: same speed at night, and no skip of any kind.
- [ ] Which per-hour handlers were muted in the midnight trace? Re-trace midnight with a smaller baseline, and log parameters for `RandomEmployees` and `Event_Thief_C:CustomEvent`.
- [ ] What calls `AISpawnPoint:OnTrafficImpactUpdated` on the hour (traffic curve per hour)?
- [ ] Is `RandomEmployees` daily (only at midnight) or hourly with a random chance?
- [ ] What is the real pause call behind `SetPauseMenu`, and can the menu open without it? (Other menus such as the PC and map don't pause, per the player.)
- [ ] When are wages paid (`UEmployeeShift:TryToPaySalary`): each hour, each shift or each day? (money doc)
- [ ] Does anything run at day start that wasn't traced (mail, quests, trading boosts, autosave)? The rollover trace shows none, but it ended 5 s after midnight.

## Sources

- Traces (`research/traces/`):
  - `2026-12-01_midnight-day-rollover.log`: midnight at 39.835 (lines ~1003-1008); spawns go on at 42.602; 109 functions baseline-muted
  - `2026-12-01_trash-throw-into-container.log`: full hour-tick listener list at 2.767 (lines ~62-85)
  - `2026-12-01_customer-visit-angry.log`: hour ticks at 44.884 and 104.887 (60 s)
  - `2026-12-01_pc-order-and-delivery.log`: minute ticks (`CheckForDeliveryStatus`) at 1 Hz from 5.153; pause menu at 21.473-23.287; hour tick at 41.971
  - `2026-12-01_close-station-sign.log`: close at 4.400, reopen at 52.768, hour tick at 27.667
  - `2026-12-01_register-checkout.log`: hour tick at 28.151
- Headers (`research/dumps/build-22000268/CXXHeaderDump/`):
  - `GSS2.hpp`: `FTimeStruct`, `AGSSGameState`, `UGSSFunctionLibrary:UpdateTime`, `UGSSEvent`, `FGSSEventTime`, `UShiftsManager`, `ACustomizationHousePart`, `UPC_DeliveryStatus`, `UGlobalEventSubsystem`, `UContractsManager`, `UAuctionsManager`, `UEmployeeTask`, `UEmployeeShift`, `FLoan`, `FGameStateSave`, `FSavedSlotStruct`
  - BP headers: `Ultra_Dynamic_Sky_BP.hpp`, `Time_Widget.hpp`, `Event_NewEmployee.hpp`, `Decoration_Clock.hpp`, `Event_MoneyTransfer.hpp`, `OldClock_animBP.hpp`, `Light_Base.hpp`, `GSSGameState_BP.hpp`
- Related docs: `money.md`, `customers.md`, `orders.md`, `fuel.md`
