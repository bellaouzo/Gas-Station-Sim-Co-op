# Workers (employees)

> **Status:** draft (static: dumps and bytecode; not traced).
> **Sources:** dump build `research/dumps/build-22000268-full` (`CXXHeaderDump`, `UHTHeaderDump`, `bytecode/`). The only traced calls are the hour-tick handlers (`2026-12-01_midnight-day-rollover.log`); none of the traced saves had a hired employee.
> **Needed by:** the worker cards on the Customers & AI list (hiring, worker AI and tasks, wages), and the README "Not synced yet" entry for employees.

## Summary

Covers hiring (a random daily offer list in the PC), the roster and its day/night shifts, the jobs employees do (register, pump, cleaning, restocking, garage, ice cream), how they claim customers and stations, wages, and what is saved.
In co-op the employees must exist once, on the host, and work for the shared station. Every machine must see the same staff, offers and schedule, and wages must leave the one shared wallet once.
Everything below is read from headers and Blueprint call lists. Anything not backed by a call list is marked *(hypothesis)*.

Key findings:
- **Offers are host RNG.** `Event_NewEmployee_C:RandomEmployees` picks candidates with `KismetMathLibrary:RandomIntegerInRange` from per-shop-level pools. The client already skips it (`Event_NewEmployee_C:CustomEvent_0` is in `ClientAuthority`), so today a client's hire tab shows its own stale list.
- **Hiring is a Blueprint click with no money call.** `PC_Employe_C:Clicked Employee` spawns the pawn (`AIManager:SpawnAICharacterSynchronously`), houses it (`Caravan:AddOwnerCharacter`) and registers it (`ShiftsManager:EmployeeHired`). The cost is the hourly wage.
- **Employees share the customer AI.** The pawn is `Employee_Base_C : AIHumanBase_BP_C`, and each job is a `UEmployeeTask` in `AAICharacterBase.CurrentActiveTask`. The mod already filters `Employee_Base_C` out of customer sync (`CustomerActors.cpp`), so **a client's own saved employees keep running their AI locally** *(hypothesis: not tested with employees in both saves)*.
- **Customer-facing jobs claim the customer, not the station.** Cashier, pump, garage and ice-cream workers check `GSSFunctionLibrary:CanAssistant`, then call `StartAssistant` on the customer's task, the same call the player's register and nozzle use. Shelves use `InteractableActor:AddEmployee`, trash uses `SetBeingCleaned`.
- **Wages are native.** `UEmployeeShift:TryToPaySalary` and `UEmployeeTask:WorkTime` have no Blueprint caller. The manual "pay" paths are Blueprint (`PC_Employe_C`, `WBP_ScheduleEmployee_C`).

## Classes

| Class | Kind | Role |
|---|---|---|
| `UShiftsManager` (`/Script/GSS2.ShiftsManager`) | native world subsystem | **The roster.** `OwnedEmployees`, `CurrentShift`, `EmployeeSchedulingInfo`. Hire and fire (`EmployeeHired`, `EmployeeFired`, delegates `OnEmployeHired` / `OnEmployeFired`), hour tick (`NextShiftStartsCheck`, `CheckSetCurrentShift`, `NewShiftStarted`), schedule setters, save (`SaveEmployee`, `LoadEmployees`, `OnGameLoaded`) |
| `UEmployeeShift` (`/Script/GSS2.EmployeeShift`) | native UObject | One per hired employee: its pawn, two prioritised jobs, shift, autopay. `TryToPaySalary`, `ShiftStarted`, `ShiftFinished`, `GoHome`, `ActivateNewTask`, `ForceNextTask`, target building bindings (`AddTargetActor`, `OnCustomerArrived`, `OnCustomerServed`, `OnFuelRestored`) |
| `UEmployeeShiftsHelper` | native BP library | What job BPs call: `CheckIfCanMoveToNextTask`, `ActivateEmployeeNewTask`, `ForceNextTaskOrHome`, `IsTargetActorWorthToGoOrAvailable`, `CheckIfStationDirty`, `CheckIfShelvesNeedRestock` |
| `UEmployeeTask : UGSSTask : UTaskBase` | native | Base of every job. `MoneyPerMinute`, `RegenerateEnergyPerMinute`, `RequirementEmployeeSkill`, `bCanEarnMoney`; `WorkTime(FTimeStruct)` per game minute; `FindAndAddAsEmployee` |
| `Employee_Cash_C`, `Employee_Fuel_C`, `Employee_Cleaning_C`, `Employee_RestockShelves_C`, `Employee_Garage_C`, `Employee_IceCreams_C`, `Employee_Home_C` (`/Game/Blueprints/AI/Humans/Employees/`), `Wait_C` (`.../AI/Humans/Task/Wait`) | BP `UEmployeeTask` | The jobs: register, pump, trash and dirt, shelves, car lift, ice cream, off duty (sit at home), idle |
| `Employee_Base_C` (`/Game/Blueprints/AICharacters/Employers/Employee_Base`) | BP pawn, parent `AIHumanBase_BP_C` | The employee. `AssignNewTask`, `AddNewTask`, `OnEmployeeTask`, `bIsTalking` (`StartTalking` / `StopTalking` while a player talks to it). The concrete pawn classes are soft references in the `ST_EmployeeByName` table and weren't loaded in the dump |
| `AAICharacterBase` (native) | native | Employee fields and getters: skills, energy, money stats, `GetHourlyRate`, `GetWorkCostPerHour`, `AddMoney`, `AddEnergy`, `AddExperience`, `OnNotEnoughFuelForTask`, `IsEmployeeClass_Helper` |
| `Event_NewEmployee_C` (`/Game/Blueprints/Events/Events/Event_NewEmployee`) | BP `UGSSEvent` | **The offer list.** `CurrentEmployee`, pools `Employees_Stage_0_1` .. `_0_9` and `NBM_Employees_Stage_0_*`; `RandomEmployees` |
| `PC_Employe_C` (`/Game/NewUI/PC/PcTabs/PC_Employe`) | BP widget | PC tab: hire cards (`WBP_Employee_C`), owned list (`WBP_OwnedEmployee_New_C`), schedule (`WBP_ScheduleMain_C`), caravans, next-offer timer (`WBP_NextEmployeeTimer_C`), "Pay all" |
| `WBP_ScheduleEmployee_C` (`/Game/Blueprints/Widgets/Schedule/`) | BP widget | One schedule row: two job pickers and checkboxes, shift picker, autopay, pay, fire |
| `Employees_hud_WBP_C` (`/Game/UI/`) | BP widget | HUD icons of owned employees; binds `OnEmployeHired` / `OnEmployeFired` |
| `UEmployeeTasksDataAsset` | data asset | `EmployeeTasks` (`FEmployeeTaskInfo`: task class, target building class, `MoneyPerMinute`, skill), `ShiftsInfo` (`FShiftsAvailable`: `StartShiftHour` per `EShiftType`) |
| `ACaravan` / `Caravan_Base_C` (`/Game/Blueprints/Buildings/EmployeeCaravans/`) | native / BP | Employee housing: `GetOwnerCharacters`, `AddOwnerCharacter`, `DestroyCharacter`. Belongs to the building doc |
| `UGlobalEventSubsystem` | native | `OnEmployeePaid(Employee, PayAmount)`, `OnEmployeeWorkTimeIncreased(Employee, AddedTime)` |
| `AInteractableActor`, `UTaskBase` | native | Claims: `bCanEmployeeUse`, `AddEmployee`, `LeaveEmployee`, `GetCurrentEmployee`, `EmployeeePosition`; `UTaskBase.Assistant`, `StartAssistant`, `StopAssistant` |
| Out of scope (DLC) | native | `ARVCampEmployee`, `URVEmployeeManager`, `FSavedRVCampEmployee`, `UDA_HireableDriver`, and the cinema, bar and cook skills |

Enums (`GSS2_enums.hpp`): `EShiftType` (`DAY`, `NIGHT`), `EEmployeeTask` (`CLEANING`, `CASH_REGISTER`, `FUEL`, `GARAGE`, `ICE_CREAM_VENDING`, `HOME`, `WAIT`, `RESTOCK`, plus DLC values), `EEmployeeSkill`, `EWorkerWorkType`.

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `UShiftsManager.OwnedEmployees` (0x0050) | `TArray<UEmployeeShift*>` | The roster | `EmployeeHired`, `EmployeeFired`, load |
| `UShiftsManager.CurrentShift` (0x0060) | `EShiftType` | Active shift | `NextShiftStartsCheck` on the hour |
| `UEmployeeShift.Employee` (0x0038) | `AAICharacterBase*` | The pawn | hire, load |
| `UEmployeeShift.EmployeeTasks` (0x0040) | `TArray<FAssignedTasksInfo>` | Up to two jobs by priority: `TaskType`, `Task`, `bTaskActive`, `TargetActors`, `TargetActorsPathNames` | schedule UI |
| `UEmployeeShift.AssignedShift` (0x0050), `bAutopay` (0x0051), `CurrentTaskPriority` (0x0054) | enum, bool, int32 | Shift, autopay switch, which job runs now | schedule UI; task switching |
| `AAICharacterBase.CurrentActiveTask` (0x0648), `TaskList` (0x0668) | `UTaskBase*`, array | Running job (shared with customers) | `Employee_Base_C:AssignNewTask` / `AddNewTask` |
| `AAICharacterBase.EmployeeSkills` (0x0750) | `TArray<FEmployeeSkill>` | Per skill: level, experience, work time, money earned, money multiplier | `AddExperience`, `UpdateSkillStats` |
| `AAICharacterBase.LeftCooldown` (0x0760), `PremiumCooldown` (0x0764) | int32 | Energy or rest timers *(hypothesis)* | work, rest, schedule UI |
| `AAICharacterBase.TotalWorkTime` (0x0768), `TotalBreakTime` (0x076C) | int32 | Stats | `WorkTime` *(hypothesis)* |
| `AAICharacterBase.TotalMoneyEarnedForSelf` (0x0770), `TotalMoneyEarnedForPlayer` (0x0774), `CurrentMoneyEarned` (0x0778) | float | Wages paid so far, money earned for the station, **wage owed now** *(hypothesis)* | `WorkTime`, pay |
| `AAICharacterBase.TotalHappy` (0x077C), `TotalAngry` (0x0780) | int32 | Customer mood counts for this worker | customer served |
| `AAICharacterBase.CleaningMoneyModify` .. `CinemaMoneyModify` (0x0784-0x079C) | float | Per-job pay multipliers | skill level |
| `Event_NewEmployee_C.CurrentEmployee` (0x00B0) | `TArray<TSoftClassPtr<AEmployee_Base_C>>` | **Today's offers** | `RandomEmployees`; a hire removes one |
| `UTaskBase.Assistant` (0x0040) | `ACharacter*` | Who serves this customer task (player or employee) | `StartAssistant` / `StopAssistant` |
| `ATrashItemBase.bBeingCleaned` (0x0249), `AInteractableDecal.bBeingCleaned` | bool | Claimed by a cleaner | `SetBeingCleaned` |
| `UEmployeeTask` subclass fields, e.g. `Employee_Fuel_C.FuelStation`, `Customer`, `Employee_Cash_C.Customer`, `Employee_RestockShelves_C.LastOperatedShelf` | refs | Current target of a job | job tick |

**Saved** (`UGSSSaveGame`):
- `SavedEmployees` (0x0BE8), `TArray<FSavedEmployee>`: pawn class, `EmployeeTasks`, `TargetActorsPathNames`, `AssignedShift`, `bAutopay`, `CurrentTaskPriority`. Written by `ShiftsManager:SaveEmployee`. Target buildings are stored as path names, so actor path stability matters (world doc).
- `SavedAICharacters` (0x00D8), `FSavedAICharacters`: the pawn, like a customer, plus its employee stats (`LeftCooldown`, `TotalWorkTime`, `CurrentMoneyEarned`, `LeftEnergy`, `EmployeeSkills`, ...). `LoadEmployees(SavedEmployees, Employees)` pairs the two on load *(hypothesis)*.
- The offer list is a Blueprint variable and is in no save struct, so it is probably rolled again on load *(hypothesis)*.

## Flow

From call lists, not traces, unless a time is given.

**Offers**
1. `Event_NewEmployee_C:CustomEvent_0(UpdatedTime)` (S), bound to `GSSGameState.OnGameTimeHoursUpdated`. It compares the hour (`EqualEqual_IntInt`) and calls `RandomEmployees` only on a match. Traced at midnight only (39.835 in `midnight-day-rollover`), and `WBP_NextEmployeeTimer_C` counts down from `TimeStruct`, so the roll is daily. `OnActorLevelChange_Event_0` also binds to the central shop's `OnActorLevelChange` (a shop level-up may roll again, hypothesis).
2. `Event_NewEmployee_C:RandomEmployees` (S): `DataTableFunctionLibrary:GetDataTableRowFromName` on `ST_EmployeeByName` (row chosen by `CentralShop.CurrentActorLevel`, hypothesis), the `NBM_` pool when `GSSGameInstance.bUseNewNpcModels`, drops classes already in `GSSGameState.Pawns` (`GSSFunctionLibrary:FiltrBySubClass`), then picks with `KismetMathLibrary:RandomIntegerInRange` into `CurrentEmployee`.

**Hiring**
1. PC, hire tab: `PC_Employe_C` builds one `WBP_Employee_C` card per `EmployeEvent.CurrentEmployee`. The card shows the wage via `GSSFunctionLibrary:GetWorkCostPerHourClass`.
2. `PC_Employe_C:Clicked Employee` (S): `Caravan:GetOwnerCharacters` (a free bed), `GameManagerLibrary:GetAIManager`, `AIManager:SpawnAICharacterSynchronously` at an `InteractableActor.EmployeeePosition`, `Caravan:AddOwnerCharacter`, `ShiftsManager:EmployeeHired` (N), `StartAI`, removes the class from `CurrentEmployee`, refreshes the HUD and may show a tutorial.
3. `ShiftsManager:EmployeeHired` (N) probably runs `CreateSetEmployeeShift` and `AddOwnedEmployee` and fires `OnEmployeHired` *(hypothesis)*.

**Schedule** (`WBP_ScheduleEmployee_C` ubergraph): jobs via `ShiftsManager:AssignNewEmployeeTask_byTaskEnum`, `RemoveTask` and `SetAssignedTaskActivationPossibility`; shift via `CanAssignEmployeeShift`, `SetEmployeeAssignedShift`, `CheckIfHasShiftConsent`, `EmployeeShift:ShiftStarted`; `SetEmployeeAutopay`; `ShiftsManager:EmployeeFired`; and a pay/rest path with `GSSPlayerState:HasEnoughMoney`, `GSSPlayerState:AddMoney`, `AICharacterBase:AddMoney`, `AICharacterBase:AddEnergy`, `ShiftsManager:ResetEmployeeLocation`. Which button runs which branch can't be read from the call list.

**Shifts**
1. Every game hour: `ShiftsManager:NextShiftStartsCheck(Hour)` (N), traced every 60 s in all traces.
2. Inside, natively *(hypothesis)*: `CheckSetCurrentShift` compares the hour with `FShiftsAvailable.StartShiftHour`, sets `CurrentShift`, calls `NewShiftStarted`, and each `UEmployeeShift` runs `ShiftStarted` or `ShiftFinished` / `GoHome` (job `Employee_Home_C`). `ResetSpecificShiftEmployeesStamina` refills energy for a shift.

**Work**
1. `Employee_Base_C:AssignNewTask` / `AddNewTask` (S) swap the job in `TaskList` and finish the old one (`FinishBeginTask`), then fire `OnEmployeeTask`.
2. Customer jobs (`Employee_Cash_C`, `Employee_Fuel_C`, `Employee_Garage_C`, `Employee_IceCreams_C`) register at their building (`EmployeeTask:FindAndAddAsEmployee`, `EmployeeShiftsHelper:IsTargetActorWorthToGoOrAvailable`), look for a customer (`FindCharacter`), check `GSSFunctionLibrary:CanAssistant`, then `StartAssistant` on the customer's task. With nothing to do they may switch job (`EmployeeShiftsHelper:CheckIfCanMoveToNextTask`, `ActivateEmployeeNewTask`, `ForceNextTaskOrHome`).
3. Cashier: `CashShop:AddItemToGroup` per product with a `RandomFloatInRange` delay, shortened by `EmployeeStatByLevelStruct.TimeReduction`, then `CashShop:FinishCashGame`. Payment probably runs through the customer's `Task Result` as for a player (`shop.md`, hypothesis).
4. Fuel: takes the nozzle (`PistolUse`), drains the tank (`RemoveFuelFromInventory` calls `InventoryComponent:AddFuel`), then `FuelStation:FinishFuelMiniGame` (payout, `fuel.md`) and `StatKeeper:AddValue`. An empty tank calls `OnNotEnoughFuelForTask`.
5. Cleaning: `GSSFunctionLibrary:GetClosestTrashToLocation`, `GetClosestDirtDecalToLocation`, `GetItemToClean`; claims with `TrashItemBase:SetBeingCleaned` / `InteractableDecal:SetBeingCleaned`; `TrashBin:EmptyTrash`.
6. Restock: `Shelf:bIsShelfBelowRestockCapacity`, claims the shelf (`InteractableActor:AddEmployee`, checked with `GetCurrentEmployee` in `CanShelfBeRefilled`), moves stock (`InventoryComponent:RemoveSoftItem` from the warehouse, `Shelf:AddProduct`), `LeaveEmployee`, rests (`GoRelax`).
7. Garage: car lift and `GSSWheeledVehicle:OnHoodInteraction`. Ice cream: `IceCreamBuilding:UpdateOrder`, `FinishOrderEmployee`.

**Claims against players**
- Register, pump, lift: the player takes the customer with the same `StartAssistant` (`CashShop_BP_C:SimpleInteraction`, `FuelPistol_C`, `CarLift_BP_C`). Only the employee path checks `CanAssistant` in Blueprint.
- `FuelStation_Bp_C:CanBeInteractable` reads `GetCurrentEmployee` and `GetCurrentUser`, so a staffed pump is probably closed to the player. `CashShop_BP_C:CanBeInteractable` doesn't read the employee; it calls `GSSFunctionLibrary:HasAllowPlayerAndCustomer` instead.
- `GoToCash_C:OnTaskSuccess` reads `GetCurrentEmployee` (the customer reacts to a cashier).

**Wages** (native, hypothesis from names and fields)
1. `UEmployeeTask:WorkTime(FTimeStruct)` each game minute: work time, energy, and `CurrentMoneyEarned` from `MoneyPerMinute` and the skill rate (`GetHourlyRate`); fires `OnEmployeeWorkTimeIncreased`.
2. `UEmployeeShift:TryToPaySalary` (returns bool): with `bAutopay` it takes the owed wage from the wallet (`SALARIES` yield, `money.md`) and fires `OnEmployeePaid`. Nothing in Blueprint calls it.
3. Unpaid or tired workers stop: `WBP_OwnedEmployee_New_C:ResumeWork` removes a stop reason (`TaskBase:RemoveReasonToStopTask`) and reloads the job (`GSSFunctionLibrary:LoadTaskIfNeeded`).
4. Manual: `PC_Employe_C:PayAllEmployeSalary` sums `CurrentMoneyEarned` for the label; the ubergraph pays with `AICharacterBase:AddMoney` and `InventoryComponent:AddMoneyInventory`. Per worker: the schedule row's pay path above.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `Event_NewEmployee_C:RandomEmployees` | post (host) | Read `CurrentEmployee`, broadcast `EmployeeOffers` |
| `Event_NewEmployee_C:CustomEvent_0` | pre (client) | Already blocked (`ClientAuthority`) |
| `PC_Employe_C:Clicked Employee` | pre (client) | Block; send `HireRequest` |
| `ShiftsManager:EmployeeHired`, `ShiftsManager:EmployeeFired` | post (host) | Roster changed: broadcast `EmployeeRoster`. `EmployeeHired` is called from Blueprint, so a UFunction hook sees it |
| `ShiftsManager:SetEmployeeAssignedShift`, `AssignNewEmployeeTask_byTaskEnum`, `RemoveTask`, `SetAssignedTaskActivationPossibility`, `SetEmployeeAutopay`, `EmployeeFired` | pre (client) / post (host) | Client: block, send `ScheduleRequest`. Host: broadcast `EmployeeRoster` |
| `ShiftsManager:NextShiftStartsCheck` | pre (client) / post (host) | Client: already blocked. Host: read `CurrentShift`, send `ShiftState` on change |
| `AI_Human_C:StartAI` | post (host) | Fires for employees too. Route `Employee_Base_C` pawns to the worker replica path instead of dropping them |
| `Employee_Base_C:AssignNewTask`, `AddNewTask` | post (host) | Job changed: update the replica (overhead widget, animation set) |
| `Employee_Cash_C:TickObject`, `Employee_Fuel_C:TickObject`, other job `TickObject` / `StartTask` | pre (client) | Block, so a client's local employees do nothing while sharing |
| `UEmployeeTask:WorkTime`, `UEmployeeShift:TryToPaySalary` | pre (client) | Block (already in the `time.md` plan). Probably called natively, so the hook may never fire; the host wallet watcher (`money.md`) catches the wage anyway |
| `TaskBase:StartAssistant` | post (host) | Already planned in `customers.md`; the assistant may be an employee, so send a worker id |
| `WBP_OwnedEmployee_New_C:ResumeWork`, `PC_Employe_C:PayAllEmployeSalary` | pre (client) | Block; send `ScheduleRequest` (resume, pay all) |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Daily offers (`RandomEmployees`) | host (RNG) | Show the host's list |
| Hire, fire, jobs, shift, autopay, manual pay, resume | host | Send a request from the PC tab; apply `EmployeeRoster` |
| Shift change | host | Apply `ShiftState` |
| Worker AI: job choice, target, claims, work timing | host (RNG) | No worker AI; show puppets |
| Work results (sale, fuel drain, stock moves, cleaning) | host | Get them through the owning system's messages (shop, fuel, maintenance) |
| Wages and energy, XP, levels | host | Mirror the wallet (`MoneyState`) and `WorkerStats` |
| Saving the roster and worker stats | host save only | Never save them into the client's own save |
| A client's own saved employees | n/a | Remove or freeze them when sharing starts, like customers |

## Sync design (draft)

| Message | Dir | Channel | Fields |
|---|---|---|---|
| EmployeeOffers | host to all | reliable | `u8 count`, per offer `string classPath` |
| HireRequest | client to host | reliable | `string classPath` |
| EmployeeRoster | host to all | reliable | per worker `u32 workerId`, `string classPath`, `u8 shift`, `bool autopay`, `u8 job[2]`, `bool jobActive[2]`, `u8 currentPriority` |
| ScheduleRequest | client to host | reliable | `u32 workerId`, `u8 op` (job, active, shift, autopay, fire, pay, payAll, resume), `u8 slot`, `u8 value` |
| ShiftState | host to all | reliable | `u8 currentShift` |
| WorkerSpawn / WorkerDespawn | host to all | reliable | `u32 workerId`, `string classPath`, transform. Could reuse the customer spawn message with a worker flag |
| WorkerState | host to all | unreliable, ~10 Hz | `u32 workerId`, transform, anim state (reuse `CustomerAnimState`), `u8 job`, `u32 targetId` |
| WorkerStats | host to all | reliable, on change | `u32 workerId`, `f32 energy`, `f32 owed`, per skill level and XP |

## Open questions / next traces

- [ ] **Trace: hire.** Load a save with a free caravan bed. Open the PC, hire tab, hire one offer, then close the PC. Watch `PC_Employe_C:Clicked Employee`, `AIManager:SpawnAICharacterSynchronously`, `ShiftsManager:EmployeeHired`, `ShiftsManager:CreateSetEmployeeShift`, `ShiftsManager:AddOwnedEmployee`, `AI_Human_C:StartAI`, `Caravan:AddOwnerCharacter` and any `GSSPlayerState:SubtractMoney`. Answers: is hiring free, where does the worker spawn, what is its first job.
- [ ] **Trace: offer roll.** Stand idle through midnight, then level up the central shop. Watch `Event_NewEmployee_C:CustomEvent_0`, `Event_NewEmployee_C:RandomEmployees`, `Event_NewEmployee_C:OnActorLevelChange_Event_0`, and read `CurrentEmployee` before and after with CoopProbe. Then save, reload and read it again. Answers: daily or not, how many offers, saved or rerolled.
- [ ] **Trace: shift change.** Put one worker on DAY and one on NIGHT and wait through both start hours. Watch `ShiftsManager:NextShiftStartsCheck`, `CheckSetCurrentShift`, `NewShiftStarted`, `EmployeeShift:ShiftStarted`, `EmployeeShift:ShiftFinished`, `EmployeeShift:GoHome`, `ShiftsManager:ResetSpecificShiftEmployeesStamina`, `Employee_Home_C:StartTask`. Answers: the shift start hours.
- [ ] **Trace: wages.** With autopay on, let a worker work one game day. Then turn autopay off with little money and wait. Then pay from the schedule row, press "Pay all" and resume the worker. Watch `UEmployeeTask:WorkTime`, `EmployeeShift:TryToPaySalary`, `GSSPlayerState:SubtractMoney`, `GSSPlayerState:AddMoney`, `AICharacterBase:AddMoney`, `InventoryComponent:AddMoneyInventory`, `TaskBase:AddReasonToStopTask`, `WBP_OwnedEmployee_New_C:ResumeWork`. Answers: when and how wages leave the wallet, and what an unpaid worker does.
- [ ] **Trace: cashier and pump worker.** Give a worker Cash, let two customers check out, and while one is being served press E on the register. Repeat with Fuel and the pump. Watch `GSSFunctionLibrary:CanAssistant`, `TaskBase:StartAssistant`, `CashShop:AddItemToGroup`, `CashShop:FinishCashGame`, `AIHumanBase_BP_C:Task Result`, `GSSPlayerState:AddMoney`, `CashShop_BP_C:CanBeInteractable`, `FuelStation_Bp_C:CanBeInteractable`, `FuelPistol_C:PistolUse`, `FuelStation:FinishFuelMiniGame`. Answers: does worker income pay through `Task Result`, and can a player take a customer a worker holds.
- [ ] **Trace: cleaner and restocker.** Drop trash and empty a shelf near a cleaner and a restocker, then pick up the trash the cleaner walks to. Watch `TrashItemBase:SetBeingCleaned`, `InteractableDecal:SetBeingCleaned`, `TrashBin:EmptyTrash`, `InteractableActor:AddEmployee`, `InteractableActor:LeaveEmployee`, `Shelf:AddProduct`, `InventoryComponent:RemoveSoftItem`.
- [ ] **Trace: fire.** Fire a worker from the schedule. Watch `ShiftsManager:EmployeeFired`, `ShiftsManager:RemoveFiredEmployeeByRef`, `Caravan:DestroyCharacter`, `AICharacterBase:DestroySelf`, and any money call.
- [ ] **Co-op check (Joel runs it):** both saves with hired workers, customers shared. Do the client's own workers keep working, and do they serve replica customers or pay into the client wallet?
- [ ] Does native `StartAssistant` refuse a task that already has an `Assistant`? What does `HasAllowPlayerAndCustomer` check?
- [ ] Are happy and angry outcomes for worker-served customers rolled natively (`FEmployeeStatByLevelStruct.HappyPercentChance`, `AngryPercentChance`, `AICharacterBase:CalculateHappyAngry`)?

### Randomness

- `Event_NewEmployee_C:RandomEmployees`: `KismetMathLibrary:RandomIntegerInRange` (which candidates are offered).
- `Employee_Cash_C:ExecuteUbergraph_Employee_Cash`, `Employee_Fuel_C:ExecuteUbergraph_Employee_Fuel`, `Employee_IceCreams_C:ExecuteUbergraph_Employee_IceCreams`: `KismetMathLibrary:RandomFloatInRange` (work delay into `RandomTimeKamil`, hypothesis).
- Native, unseen: the happy/angry chances in `FEmployeeStatByLevelStruct` *(hypothesis)*. No `RandomStream` in any employee class.

## Sources

- Trace: `research/traces/2026-12-01_midnight-day-rollover.log` (lines ~1003-1006: `NextShiftStartsCheck`, `CustomEvent_0`, `RandomEmployees`).
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`):
  - `GSS2.hpp`: `UShiftsManager`, `UEmployeeShift`, `UEmployeeShiftsHelper`, `UEmployeeTask`, `UEmployeeTasksDataAsset`, `UTaskBase`, `AAICharacterBase`, `AInteractableActor`, `ACaravan`, `UGlobalEventSubsystem`, `UGSSSaveGame`, `FSavedEmployee`, `FSavedAICharacters`, `FAssignedTasksInfo`, `FEmployeeSkill`, `FEmployeeStatByLevelStruct`, `FEmployeeTaskInfo`, `FShiftsAvailable`, `FTaskStopReason`
  - BP headers: `Employee_Base.hpp`, `Employee_Cash.hpp`, `Employee_Fuel.hpp`, `Employee_Cleaning.hpp`, `Employee_RestockShelves.hpp`, `Employee_Garage.hpp`, `Employee_IceCreams.hpp`, `Employee_Home.hpp`, `Event_NewEmployee.hpp`, `PC_Employe.hpp`, `WBP_ScheduleEmployee.hpp`
- UHT: `UHTHeaderDump/GSS2/Public/EmployeeShift.h`, `ShiftsManager.h`, `EmployeeTask.h`, `OnEmployeePaidDelegate.h`
- Bytecode (`bytecode/`): `Event_NewEmployee_C`, `PC_Employe_C`, `WBP_ScheduleEmployee_C`, `WBP_OwnedEmployee_New_C`, `WBP_Employee_C`, `Employee_Base_C`, the `Employee_*_C` jobs, `FuelStation_Bp_C`, `CashShop_BP_C`, `GoToCash_C`, `Employees_hud_WBP_C`
- Mod: `mod/GSSCoop/src/game/customers/ClientAuthority.cpp`, `CustomerActors.cpp`
- Related docs: `customers.md`, `fuel.md`, `shop.md`, `money.md`, `time.md`, `interaction.md`
