# Workers (employees)

> **Status:** mapped. A joined client's copies of the host's workers are frozen and posed from the host, and workers hired mid-session show up as replicas (see "Implemented: frozen worker copies" and "Implemented: workers on clients"; neither is tested in game yet). Still to trace: when wages leave the wallet, the shift hours, and whether the freeze stops everything the copies did (see the open questions). Hiring, the schedule and the PC tabs on a client now go through the host (see "Implemented: hiring and the schedule on clients"; not tested in game yet).
> **Sources:** dump build `research/dumps/build-22000268-full` (`CXXHeaderDump`, `UHTHeaderDump`, `bytecode/`); traces `research/traces/2026-12-01_midnight-day-rollover.log` (39.835), `2026-12-02_continue-from-menu.log` (6.814), `2026-12-02_item-drop-throw-litter.log` (6.945); the mod's `ClientAuthority`, `CustomerActors`, `CheckoutHost`, `StatsShare`.
> **Needed by:** the worker cards on the Customers & AI list (hiring, worker AI and tasks, wages), and the README "Not synced yet" entry for employees.

## Summary

Covers hiring (a random offer list in the PC), the roster and its day and night shifts, the jobs employees do (register, pump, cleaning, restocking, garage, ice cream), how they claim customers and stations, wages, and what is saved.
In co-op the workers must exist once, run on the host, and work for the shared station. Every machine must see the same staff, offers and schedule, and wages must leave the one shared wallet once.

Key findings:
- **A joined client runs a second copy of every host worker.** Joining loads the host's save (`save.md`), and the save holds the roster (`SavedEmployees`) and the pawns (`SavedAICharacters`). The mod removes the client's loaded customers but keeps `Employee_Base_C` pawns (`customer_of` in `CustomerActors.cpp`), so each worker exists on both machines and the client's copy does its job too. Its shelf, warehouse, trash and wallet changes are then reported to the host by the shipped polls as if the client player made them *(hypothesis: double restocking and double wages; trace "client copies")*.
- **Offers are rolled on every load, not only at midnight (traced).** `Event_NewEmployee_C:InitializeEvent` calls `RandomEmployees` when the game loads (6.814 in `continue-from-menu`), and `CustomEvent_0` calls it at midnight. The offer list is a Blueprint variable in no save struct, so it is rerolled on load. Clients block only `CustomEvent_0`, so a joined client rolls its own list at load and can hire from it. That hire exists only on the client.
- **Hiring is one Blueprint function with no money call.** `PC_Employe_C:Clicked Employee` spawns the pawn (`AIManager:SpawnAICharacterSynchronously`), gives it a bed (`Caravan:AddOwnerCharacter`), registers it (`ShiftsManager:EmployeeHired`) and starts its AI. The gamepad path ends in the same function, so it is the one place to block a client's hire.
- **The schedule UI calls natives straight from bytecode.** Every `ShiftsManager` setter (`SetEmployeeAssignedShift`, `AssignNewEmployeeTask_byTaskEnum`, `SetEmployeeAutopay`, `EmployeeFired`, ...) is called from `WBP_ScheduleEmployee_C`'s ubergraph, so none can be blocked (ADR 0002). Block the widget's button and picker events instead.
- **Employees share the customer AI.** The pawn is `Employee_Base_C : AIHumanBase_BP_C`, and each job is a `UEmployeeTask` in `AAICharacterBase.CurrentActiveTask`. Customer-facing jobs (cash, fuel, garage, ice cream) check `GSSFunctionLibrary:CanAssistant` and call `StartAssistant` on the customer's task, as the player's register and nozzle do. The host already refuses a client's checkout of a customer an employee serves (`CheckoutHost`).
- **Wages and work time are native with no Blueprint caller.** `UEmployeeShift:TryToPaySalary` and `UEmployeeTask:WorkTime` are `BlueprintCallable` but no Blueprint calls them. Whether a hook can see or block them depends on whether C++ calls them through `ProcessEvent` (a delegate) or directly. Energy has no reflected field at all; only `GetEnergy` and `AddEnergy` reach it.

## Classes

| Class | Kind | Role |
|---|---|---|
| `UShiftsManager` (`/Script/GSS2.ShiftsManager`) | native world subsystem | **The roster.** `OwnedEmployees`, `CurrentShift`, `EmployeeSchedulingInfo`. Hire and fire (`EmployeeHired`, `CreateSetEmployeeShift`, `AddOwnedEmployee`, `EmployeeFired`, `RemoveFiredEmployeeByRef`; delegates `OnEmployeHired` / `OnEmployeFired`), hour tick (`NextShiftStartsCheck`, `CheckSetCurrentShift`, `NewShiftStarted`, `ResetSpecificShiftEmployeesStamina`), schedule setters, save (`SaveEmployee`, `LoadEmployees`, `LoadEmployee`, `OnGameLoaded`) |
| `UEmployeeShift` (`/Script/GSS2.EmployeeShift`) | native UObject | One per hired worker: its pawn, two prioritised jobs, shift, autopay. `TryToPaySalary` (returns bool), `ShiftStarted`, `ShiftFinished`, `GoHome`, `ActivateNewTask`, `ForceNextTask`, target building bindings (`AddTargetActor`, `OnCustomerArrived`, `OnCustomerServed`, `OnFuelRestored`), delegate `NewTaskAssigned` |
| `UEmployeeShiftsHelper` | native BP library | What job BPs call: `CheckIfCanMoveToNextTask`, `ActivateEmployeeNewTask`, `ForceNextTaskOrHome`, `IsTargetActorWorthToGoOrAvailable`, `CheckIfStationDirty`, `CheckIfShelvesNeedRestock` |
| `UEmployeeTask : UGSSTask : UTaskBase` | native | Base of every job. `MoneyPerMinute`, `RegenerateEnergyPerMinute`, `RequirementEmployeeSkill`, `bCanEarnMoney`; `WorkTime(FTimeStruct)`; `FindAndAddAsEmployee` |
| `Employee_Cash_C`, `Employee_Fuel_C`, `Employee_Cleaning_C`, `Employee_RestockShelves_C`, `Employee_Garage_C`, `Employee_IceCreams_C`, `Employee_Home_C` (`/Game/Blueprints/AI/Humans/Employees/`), `Wait_C` | BP `UEmployeeTask` | The jobs: register, pump, trash and dirt, shelves, car lift, ice cream, off duty (sit at home), idle. Each has `InitializeTask`, `StartTask`, `FinishBeginTask` and (except `Employee_Home_C`) `TickObject`, all funnelled into its ubergraph |
| `Employee_Base_C` (`/Game/Blueprints/AICharacters/Employers/Employee_Base`) | BP pawn, parent `AIHumanBase_BP_C` | The worker. `AssignNewTask`, `AddNewTask`, `OnEmployeeTask`, `bIsTalking` (`StartTalking` / `StopTalking` while a player talks to it). Its ubergraph reads `VIPSubsystem.CurrentVIP` and calls `TaskBase:AddReasonToStopTask` (workers pause for a VIP, hypothesis). The concrete pawn classes are soft references in `ST_EmployeeByName` and weren't loaded in the dump |
| `AAICharacterBase` | native | Worker fields and calls: skills, money stats, `GetHourlyRate`, `GetWorkCostPerHour`, `GetEnergy`, `GetEnergyPercent`, `AddMoney`, `AddEnergy`, `AddExperience`, `CalculateHappyAngry`, `OnNotEnoughFuelForTask`, `IsEmployeeClass_Helper` |
| `Event_NewEmployee_C` (`/Game/Blueprints/Events/Events/Event_NewEmployee`, parent `Event_BP_C`) | BP `UGSSEvent` | **The offer list.** `CurrentEmployee`, pools `Employees_Stage_0_1` .. `_0_9` and `NBM_Employees_Stage_0_*`; `RandomEmployees`. One instance, spawned at load by `GSSFunctionLibrary:SpawnEvent` |
| `PC_Employe_C` (`/Game/NewUI/PC/PcTabs/PC_Employe`) | BP widget | PC tab: hire cards (`WBP_Employee_C`), owned list (`WBP_OwnedEmployee_New_C`), schedule (`WBP_ScheduleMain_C`), caravans, next-offer timer (`WBP_NextEmployeeTimer_C`), "Pay all" |
| `WBP_ScheduleEmployee_C` (`/Game/Blueprints/Widgets/Schedule/`) | BP widget | One schedule row: two job pickers and checkboxes, shift picker, autopay, pay, fire |
| `WBP_OwnedEmployee_New_C` | BP widget | Owned worker card: `ResumeWork` (clears a stop reason) |
| `Employees_hud_WBP_C` (`/Game/UI/`) | BP widget | HUD icons of owned workers; binds `OnEmployeHired` / `OnEmployeFired` and reads `GetOwnedEmployees` on `OnFinishGameLoaded_Event_0` (traced at load) |
| `UEmployeeTasksDataAsset` | data asset | `EmployeeTasks` (`FEmployeeTaskInfo`: task class, target building class, `MoneyPerMinute`, skill), `ShiftsInfo` (`FShiftsAvailable`: `StartShiftHour` per `EShiftType`). Reached from `UShiftsManager.EmployeeSchedulingInfo` and `AGSSWorldSettings.EmployeeTasksInfo` (0x0450) |
| `ACaravan` / `Caravan_Base_C` (`/Game/Blueprints/Buildings/EmployeeCaravans/`) | native / BP | Worker housing: `GetOwnerCharacters`, `AddOwnerCharacter`, `DestroyCharacter`. Bought in the PC (`building.md`, `FCamperStruct.EmployeeHomeLevelName`) |
| `UGlobalEventSubsystem` | native | `OnEmployeePaid(Employee, PayAmount)`, `OnEmployeeWorkTimeIncreased(Employee, AddedTime)`. No Blueprint binds either |
| `AInteractableActor`, `UTaskBase` | native | Claims: `bCanEmployeeUse`, `AddEmployee`, `LeaveEmployee`, `GetCurrentEmployee`, `EmployeeePosition`; `UTaskBase.Assistant`, `StartAssistant`, `StopAssistant`, `AddReasonToStopTask`, `RemoveReasonToStopTask` |
| Out of scope (DLC) | native | `ARVCampEmployee`, `URVEmployeeManager`, `FSavedRVCampEmployee`, `UDA_HireableDriver`, and the cinema, bar and boat skills |

Enums (`GSS2_enums.hpp`): `EShiftType` (`DAY` 0, `NIGHT` 1), `EEmployeeTask` (`CLEANING` 0, `CASH_REGISTER` 1, `FUEL` 2, `GARAGE` 3, `ICE_CREAM_VENDING` 4, `HOME` 7, `WAIT` 8, `RESTOCK` 9, plus DLC values), `EEmployeeSkill`, `EWorkerWorkType`.

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `UShiftsManager.OwnedEmployees` (0x0050) | `TArray<UEmployeeShift*>` | The roster, in hire order | `EmployeeHired`, `EmployeeFired`, load |
| `UShiftsManager.CurrentShift` (0x0060) | `EShiftType` | Active shift | `NextShiftStartsCheck` on the hour |
| `UEmployeeShift.Employee` (0x0038) | `AAICharacterBase*` | The pawn | hire, load |
| `UEmployeeShift.EmployeeTasks` (0x0040) | `TArray<FAssignedTasksInfo>` | Up to two jobs by priority: `TaskType`, `Task` (soft class), `bTaskActive`, `TargetActors`, `TargetActorsPathNames` | schedule UI |
| `UEmployeeShift.AssignedShift` (0x0050), `bAutopay` (0x0051), `CurrentTaskPriority` (0x0054) | enum, bool, int32 | Shift, autopay switch, which job runs now | schedule UI; job switching |
| `AAICharacterBase.CurrentActiveTask` (0x0648), `TaskList` (0x0668) | `UTaskBase*`, array | Running job (shared with customers) | `Employee_Base_C:AssignNewTask` / `AddNewTask` |
| `AAICharacterBase.EmployeeSkills` (0x0750) | `TArray<FEmployeeSkill>` | Per skill: level, experience, work time, money earned, money multiplier | `AddExperience`, `UpdateSkillStats` |
| `AAICharacterBase.LeftCooldown` (0x0760), `PremiumCooldown` (0x0764) | int32 | Rest timers *(hypothesis)* | work, rest, schedule UI |
| `AAICharacterBase.TotalWorkTime` (0x0768), `TotalBreakTime` (0x076C) | int32 | Stats | `WorkTime` *(hypothesis)* |
| `AAICharacterBase.TotalMoneyEarnedForSelf` (0x0770), `TotalMoneyEarnedForPlayer` (0x0774), `CurrentMoneyEarned` (0x0778) | float | Wages paid so far, money earned for the station, **wage owed now** (the "Pay all" label sums it) | `WorkTime`, pay |
| `AAICharacterBase.TotalHappy` (0x077C), `TotalAngry` (0x0780) | int32 | Customer mood counts for this worker | customer served |
| Energy | not reflected | Read with `GetEnergy` / `GetEnergyPercent`, changed with `AddEnergy`; saved as `FSavedAICharacters.LeftEnergy` | work, rest, pay path, `ResetSpecificShiftEmployeesStamina` |
| `Event_NewEmployee_C.CurrentEmployee` (0x00B0) | `TArray<TSoftClassPtr<AEmployee_Base_C>>` | **The offers** | `RandomEmployees` (load, midnight, central shop level change); a hire removes one |
| `UTaskBase.Assistant` (0x0040) | `ACharacter*` | Who serves this customer task (player, employee or puppet) | `StartAssistant` / `StopAssistant` |
| `ATrashItemBase.bBeingCleaned` (0x03B8), `AInteractableDecal.bBeingCleaned` (0x0249) | bool | Claimed by a cleaner | `SetBeingCleaned` |
| `AInteractableActor.GetCurrentEmployee()` | getter (storage unknown) | Worker registered at a shelf, register or pump | `AddEmployee`, `LeaveEmployee` |
| Job fields, e.g. `Employee_Fuel_C.FuelStation`, `Customer`, `Employee_Cash_C.Customer`, `Employee_RestockShelves_C.LastOperatedShelf` | refs | Current target of a job | job tick |

**Saved** (`UGSSSaveGame`):
- `SavedEmployees` (0x0BE8), `TArray<FSavedEmployee>`: pawn class, `EmployeeTasks`, `TargetActorsPathNames`, `AssignedShift`, `bAutopay`, `CurrentTaskPriority`. Written by `ShiftsManager:SaveEmployee`. Target buildings are path names, so actor path stability matters (`world.md`).
- `SavedAICharacters` (0x00D8), `FSavedAICharacters`: the pawn like a customer (`PathName`, `Transform`, tasks) plus `LeftCooldown`, `TotalWorkTime`, `TotalBreakTime`, the money fields, `TotalHappy`, `TotalAngry`, `LeftEnergy`, `EmployeeSkills`. `LoadEmployees(SavedEmployees, Employees)` pairs the two on load *(hypothesis)*.
- The offer list is in no save struct and is rolled again at load (traced).

## Flow

From call lists unless a trace time is given.

**Offers**
1. Load: `GSSFunctionLibrary:SpawnEvent` (N) spawns the event, then `Event_NewEmployee_C:InitializeEvent` (S), `GSSEvent:InitializeEvent` (N), **`Event_NewEmployee_C:RandomEmployees`** (S), `GSSFunctionLibrary:FiltrBySubClass` (N), `GSSEvent:ActivateEvent` (N), `GSSEvent:LoadGameEvent` (N). Traced at 6.814 in `2026-12-02_continue-from-menu.log`. The ubergraph also binds `GSSGameState.OnGameTimeHoursUpdated` and the central shop's `InteractableActor.OnActorLevelChange` here.
2. Every hour: `Event_NewEmployee_C:CustomEvent_0(UpdatedTime)` (S) compares the hour (`EqualEqual_IntInt`) and calls `RandomEmployees` only at midnight (39.835 in `midnight-day-rollover`, 6.945 in `item-drop-throw-litter`; the other traced hour ticks return early).
3. Central shop level change: `Event_NewEmployee_C:OnActorLevelChange_Event_0` (S), then `RandomEmployees` (not traced).
4. `RandomEmployees` (S): `DataTableFunctionLibrary:GetDataTableRowFromName` on `ST_EmployeeByName` (row by `CentralShop.CurrentActorLevel`, hypothesis), the `NBM_` pool when `GSSGameInstance.bUseNewNpcModels`, drops classes already in `GSSGameState.Pawns` (`FiltrBySubClass`), then `Array_Clear` and `RandomIntegerInRange` picks into `CurrentEmployee`.

**Hiring**
1. PC, hire tab: `PC_Employe_C` builds one `WBP_Employee_C` card per `EmployeEvent.CurrentEmployee`. The card shows the wage with `GSSFunctionLibrary:GetWorkCostPerHourClass`.
2. `PC_Employe_C:Clicked Employee` (S), reached from `WBP_Employee_C:Clicked` and the gamepad (`GamePadHireEmployee`): `Caravan:GetOwnerCharacters` (a free bed), `GameManagerLibrary:GetAIManager`, `AIManager:SpawnAICharacterSynchronously` at the bed, `Caravan:AddOwnerCharacter`, `ShiftsManager:EmployeeHired` (N), `StartAI`, removes the class from `CurrentEmployee`, refreshes the tab and the HUD, may show a tutorial. No money call.
3. `ShiftsManager:EmployeeHired` (N) probably runs `CreateSetEmployeeShift` and `AddOwnedEmployee` and fires `OnEmployeHired`, which `Employees_hud_WBP_C:OnEmployeHired_Event_0` hears *(hypothesis)*.

**Schedule** (`WBP_ScheduleEmployee_C` ubergraph; which button runs which branch is read from the widget names only)
- Jobs: the two job pickers and checkboxes call `ShiftsManager:AssignNewEmployeeTask_byTaskEnum`, `RemoveAvailableTask` (`ShiftsManager:RemoveTask`) and `SetAssignedTaskActivationPossibility`.
- Shift: the shift picker calls `CanAssignEmployeeShift`, `SetEmployeeAssignedShift`, `CheckIfHasShiftConsent`, `EmployeeShift:ShiftStarted`.
- Autopay: `ShiftsManager:SetEmployeeAutopay`.
- Fire: the fire button opens a confirm; `OnClickedYes` runs `ShiftsManager:EmployeeFired`.
- Pay (`neumorph_button_1`, `ComponentBoundEvent_11`; traced in `2026-12-09_worker-wages.log` at 240.273): `HasEnoughMoney`, `GSSPlayerState:AddMoney(SALARIES, -wage, bTrackEconomy=True)`, `AICharacterBase:AddMoney(+wage)` on the worker, `RefreshVisualsAfterPay`, `ShiftsManager:CheckIfHasShiftConsent`, `EmployeeShift:ShiftStarted`. No `AddEnergy` or `ResetEmployeeLocation`.
- Premium (`neumorph_button`, `ComponentBoundEvent_8`; traced in `2026-12-09_worker-hire-schedule.log` at 166.369): `HasEnoughMoney`, `GSSPlayerState:AddMoney(SALARIES, -200)`, `AICharacterBase:AddMoney` on the worker (9.59 here), `AICharacterBase:AddEnergy`, `RefreshVisualsAfterPay`. A paid energy refill.
- `Button_146` (`ComponentBoundEvent_16`) only shows an alert (`ShowMessageOnScreen`). It is the cover over the shift picker that says the shift can only change while the worker rests; the game decides that when it builds the row, not at the click.
- `Button_info` (`ComponentBoundEvent_12`) toggles the skill and level view; UI only.
- Resume: `WBP_OwnedEmployee_New_C:ResumeWork` calls `TaskBase:RemoveReasonToStopTask` and `GSSFunctionLibrary:LoadTaskIfNeeded`.
- Pay all: `PC_Employe_C:PayAllEmployeSalary` sums `CurrentMoneyEarned` for the label; the ubergraph pays with `AICharacterBase:AddMoney` and `InventoryComponent:AddMoneyInventory` on the player's `ItemInventory` (the wallet, `money.md`).

**Hire** (`2026-12-09_worker-hire-schedule.log`, 8.982): `WBP_Employee_C` button, `PC_Employe_C:Clicked Employee`, `AIManager:SpawnAICharacterSynchronously(class, Home=caravan)`, `Caravan:AddOwnerCharacter`, `StartAI` (job `Employee_Home_C`), then `ShiftsManager:EmployeeHired`. Hiring is free: no money call. Picking the first job runs `AssignNewEmployeeTask_byTaskEnum`; the job checkboxes run `SetAssignedTaskActivationPossibility`. `PC_Employe_C` is destroyed when the PC closes and rebuilt when it opens.

**Shifts**
1. Every game hour: `ShiftsManager:NextShiftStartsCheck` (N, top level, so a delegate through `ProcessEvent`, no arguments in the trace), traced every 60 s in all traces.
2. Inside, natively *(hypothesis)*: `CheckSetCurrentShift` compares the hour with `FShiftsAvailable.StartShiftHour`, sets `CurrentShift`, calls `NewShiftStarted`, and each `UEmployeeShift` runs `ShiftStarted` or `ShiftFinished` / `GoHome` (job `Employee_Home_C`). `ResetSpecificShiftEmployeesStamina` refills energy for a shift. `Employee_Fuel_C` also calls `EmployeeShift:ShiftFinished` itself.
3. The shifts are DAY 08:00 to 20:00 and NIGHT 20:00 to 08:00 (`2026-12-09_worker-shift-change.log`: the change at 561.816 and 1280.224, where each worker's `EmployeeShift:OnInitializeTaskCharacter` runs as its Home task starts or ends).
4. Midnight runs `Event_NewEmployee_C:RandomEmployees`, so the offers change each day. A load (F9) rolls them too: `InitializeEvent`, `RandomEmployees`, then `LoadGameEvent` (`2026-12-09_worker-hire-schedule-2.log`).

**Work**
1. `Employee_Base_C:AssignNewTask` / `AddNewTask` (S) swap the job in `TaskList`, finish the old one (`FinishBeginTask`) and fire `OnEmployeeTask`.
2. Customer jobs (`Employee_Cash_C`, `Employee_Fuel_C`, `Employee_Garage_C`, `Employee_IceCreams_C`) register at their building (`EmployeeTask:FindAndAddAsEmployee`, `EmployeeShiftsHelper:IsTargetActorWorthToGoOrAvailable`), look for a customer (`FindCharacter`, `GetCurrentUser`), check `GSSFunctionLibrary:CanAssistant`, then `StartAssistant` on the customer's task. With nothing to do they may switch job (`CheckIfCanMoveToNextTask`, `ActivateEmployeeNewTask`, `ForceNextTaskOrHome`).
3. Cashier: `CashShop:AddItemToGroup` per product with a `RandomFloatInRange` delay (`RandomTimeKamil`), shortened by `EmployeeStatByLevelStruct.TimeReduction`, then `CashShop:FinishCashGame`. Payment probably runs through the customer's `Task Result`, scaled by the worker's skill (`money.md`, hypothesis).
4. Fuel: takes the nozzle (`PistolUse`), drains the tank (`RemoveFuelFromInventory` calls `InventoryComponent:AddFuel`), then `FuelStation:FinishFuelMiniGame` (payout, `fuel.md`) and `StatKeeper:AddValue`. An empty tank calls `OnNotEnoughFuelForTask`.
5. Cleaning: `GSSFunctionLibrary:GetItemToClean`, `GetClosestTrashToLocation`, `GetClosestDirtDecalToLocation`; claims with `TrashItemBase:SetBeingCleaned` / `InteractableDecal:SetBeingCleaned`; destroys the piece or calls `TrashBin:EmptyTrash`; `StatKeeper:AddValue`.
6. Restock: `Shelf:bIsShelfBelowRestockCapacity`, claims the shelf (`InteractableActor:AddEmployee`, checked with `GetCurrentEmployee` in `CanShelfBeRefilled`), moves stock (`InventoryComponent:RemoveSoftItem` from the warehouse, `Shelf:AddProduct`), `LeaveEmployee`, rests (`GoRelax`).
7. Garage: car lift (`StartCarLift`) and `GSSWheeledVehicle:OnHoodInteraction`. Ice cream: `IceCreamBuilding:UpdateOrder`, `FinishOrderEmployee`.

**Claims against players**
- Register, pump, lift: the player takes the customer with the same `StartAssistant` (`CashShop_BP_C:SimpleInteraction`, `FuelPistol_C`, `CarLift_BP_C`). Only the employee path checks `CanAssistant` in Blueprint. On the host, a client's Serve sets the client's puppet as `Assistant`, so the host's workers probably skip that customer *(hypothesis: `CanAssistant` refuses a task that has an assistant)*.
- A staffed register or pump is closed to the player (`2026-12-09_worker-cash-fuel.log`): the click runs `ShowInteractionAlertMessage` ("can't use it right now") and nothing else, at the register at 46.085 and the pump at 129.221. The pump checks `GetCurrentEmployee` in `CanBeInteractable`; the register's check goes through `HasAllowPlayerAndCustomer`. Since the host now reports a worker as the customer's assistant (`CustomerTask` assistant 255), a client's register no longer overrides that check for such a customer.
- Worker sales pay like a player's: `Task Result` with the worker as `Instaginator`, then `AddMoney(PRODUCTS)` scaled by the worker's skill (x1.11 at the register, x0.9 at the pump here). The task ends TaskIgnore, or TaskFalse with `UpdateHappyAngry(-1)`, never TaskSuccess, and `CalculateHappyAngry` never ran.
- `GoToCash_C:OnTaskSuccess` reads `GetCurrentEmployee` (the customer reacts to a cashier).

**Wages** (`2026-12-09_worker-wages.log`; one game hour is 60 s there)
1. `UEmployeeTask:WorkTime(FTimeStruct)` runs once per game minute (N, top level, 244 calls in 243 s) alongside the clock widgets, so it is a delegate through `ProcessEvent` and a client block on it works. It adds work time, energy and `CurrentMoneyEarned` *(from the fields)*.
2. `UEmployeeShift:TryToPaySalary` never shows in any trace, so C++ calls it directly. Autopay pays at the shift change: in a whole game day (`2026-12-09_worker-shift-change.log`) the wallet went from $667.65 to $759.19 with the wages taken natively inside `NextShiftStartsCheck` or `EmployeeShift:OnInitializeTaskCharacter`, with no hooked `AddMoney(SALARIES)`. On a client the first is blocked (`ClientAuthority`), and the freeze keeps the copies at home.
3. Unpaid or tired workers stop with a stop reason (`Employee_Base_C` calls `TaskBase:AddReasonToStopTask`); `ResumeWork` removes it.
4. The pay button (`neumorph_button_1`, event 11) runs `AddMoney(SALARIES, -wage)`, then the worker's `AddMoney`, `CheckIfHasShiftConsent` and `ShiftStarted`. Premium (`neumorph_button`, event 8) costs $200 and calls `AddEnergy`. `Button_146` (event 16) only shows an alert over the shift picker: the shift can change only while the worker rests.

**Schedule handlers** (`2026-12-09_worker-hire-schedule-2.log`)
- Shift: `Shift_Picker ..._7` calls `SetEmployeeAssignedShift`; `CanAssignEmployeeShift` runs when the picker opens.
- Autopay: `AutoPay_CheckBox ..._9` calls `SetEmployeeAutopay`. The first toggle showed a minus animation with no hooked `AddMoney` *(hypothesis: turning it on pays what is owed natively)*.
- Fire: `FireEmployee_Button ..._4`, then `OnClickedYes`. While wages were owed, `OnClickedYes` ran only `ShowMessageOnScreen` and the worker stayed (L7611-7612). After paying, it ran `EmployeeFired` and `Caravan:DestroyCharacter` (L8106-8167). The host applies the same rule to a client's fire (`check_schedule`).

**On a joined client before the freeze** (static, hypothesis; the frozen copies and the `NextShiftStartsCheck` block replace most of this)
1. The client loads the host's save. `ShiftsManager:LoadEmployees` builds the same roster, and the pawns spawn from `SavedAICharacters`. `CustomerReplicas` removes every loaded non-employee AI pawn and leaves the workers.
2. `Event_NewEmployee_C:InitializeEvent` rolls a fresh offer list (not blocked). `CustomEvent_0` and `NextShiftStartsCheck` are blocked, so the client's shift never changes.
3. Each worker's job runs on the client too: the restocker moves the client's warehouse stock onto the client's shelves, which `ShelfShare` and `WarehouseShare` report to the host; the cleaner sweeps host trash through action 40 (`maintenance.md`); `StatKeeper:AddValue` from its jobs stays local (`StatsShare`). Wages come at the shift change inside natives the client blocks or never reaches with frozen copies, so no wage should leave a client's wallet; trace 5 checks it.

## Hook points

Blockable means a Blueprint function or a native reached through `ProcessEvent`. A native called straight from bytecode can only be observed.

| Function | Kind | Pre/Post | Use |
|---|---|---|---|
| `Event_NewEmployee_C:RandomEmployees` | BP, blockable | block (client) / post (host) | Shipped: client blocked (`ClientAuthority`), list mirrored. It covers load, midnight and level change at once (today only `CustomEvent_0` is blocked). Host: the field mirror reads `CurrentEmployee` |
| `Event_NewEmployee_C:CustomEvent_0` | BP | block (client) | Shipped (`ClientAuthority`). Redundant once `RandomEmployees` is blocked, harmless to keep |
| `PC_Employe_C:Clicked Employee` | BP, blockable | block (client) / pre (host) | Client: block, send the hire action with the offer's class. Host: one choke point for its own player's hires too |
| `ShiftsManager:EmployeeHired`, `ShiftsManager:EmployeeFired` | native from bytecode | post (host) | Roster changed: send `WorkerRoster`. Observe only |
| `WBP_ScheduleEmployee_C:BndEvt__WBP_ScheduleEmployee_FirstJob_Picker_K2Node_ComponentBoundEvent_0_OnSelectionChangedEvent__DelegateSignature`, `..._SecondJob_Picker_K2Node_ComponentBoundEvent_2_...` | BP, blockable | block (client) | Job choice: send the schedule action |
| `WBP_ScheduleEmployee_C:BndEvt__WBP_ScheduleEmployee_FirstJob_CheckBox_K2Node_ComponentBoundEvent_3_OnCheckBoxComponentStateChanged__DelegateSignature`, `..._SecondJob_CheckBox_K2Node_ComponentBoundEvent_1_...` | BP, blockable | block (client) | Job on or off |
| `WBP_ScheduleEmployee_C:BndEvt__WBP_ScheduleEmployee_Shift_Picker_K2Node_ComponentBoundEvent_7_OnSelectionChangedEvent__DelegateSignature` | BP, blockable | block (client) | Shift |
| `WBP_ScheduleEmployee_C:BndEvt__WBP_ScheduleEmployee_AutoPay_CheckBox_K2Node_ComponentBoundEvent_9_OnCheckBoxComponentStateChanged__DelegateSignature` | BP, blockable | block (client) | Autopay |
| `WBP_ScheduleEmployee_C:OnClickedYes` | BP, blockable | block (client) | Fire, after the confirm |
| `WBP_ScheduleEmployee_C:BndEvt__WBP_ScheduleEmployee_neumorph_button_K2Node_ComponentBoundEvent_8_ButtonClicked__DelegateSignature`, `..._neumorph_button_1_K2Node_ComponentBoundEvent_11_...`, `..._Button_146_K2Node_ComponentBoundEvent_16_OnButtonClickedEvent__DelegateSignature` | BP, blockable | block (client) | Premium ($200 energy refill), pay, and the shift alert (traced) |
| `PC_Employe_C:BndEvt__PayAllEmployeeSalary_K2Node_ComponentBoundEvent_7_OnButtonClickedEvent__DelegateSignature` | BP, blockable | block (client) | Pay all |
| `WBP_OwnedEmployee_New_C:ResumeWork` | BP, blockable | block (client) | Resume |
| `ShiftsManager:SetEmployeeAssignedShift`, `AssignNewEmployeeTask_byTaskEnum`, `RemoveTask`, `SetAssignedTaskActivationPossibility`, `SetEmployeeAutopay`, `ResetEmployeeLocation` | native from bytecode | post (host) | Observe only. The host sends `WorkerRoster` after any of them; the client applies them by calling the same natives with its own `UEmployeeShift` |
| `ShiftsManager:NextShiftStartsCheck` | native via delegate | block (client) / post (host) | Client: shipped block. Host: the field mirror reads `CurrentShift` |
| `EmployeeTask:WorkTime`, `EmployeeShift:TryToPaySalary` | native, no BP caller | block (client) | Shipped (`WorkerFreeze`), but it works only if C++ reaches them through `ProcessEvent` *(hypothesis: `WorkTime` is a private `UFUNCTION` with an `FTimeStruct` parameter, so probably a dynamic delegate on the game clock)*. The "skipped worker work time" log line settles it |
| `Employee_Cash_C:ExecuteUbergraph_Employee_Cash`, `Employee_Fuel_C:ExecuteUbergraph_Employee_Fuel`, `Employee_Cleaning_C:ExecuteUbergraph_Employee_Cleaning`, `Employee_RestockShelves_C:ExecuteUbergraph_Employee_RestockShelves`, `Employee_Garage_C:ExecuteUbergraph_Employee_Garage`, `Employee_IceCreams_C:ExecuteUbergraph_Employee_IceCreams`, `Employee_Home_C:ExecuteUbergraph_Employee_Home`, `Wait_C:ExecuteUbergraph_Wait` | BP, blockable | block (client) | Shipped (`WorkerFreeze`). Every job event (`InitializeTask`, `StartTask`, `TickObject`, `FinishBeginTask`, montage and move callbacks, custom events) is a stub that calls the ubergraph, and the ubergraph makes the parent calls into the native `TaskBase` versions, so one block per job class stops all of it |
| `Employee_Base_C:AssignNewTask`, `AddNewTask` | BP | post (host) | Job changed: send the job in `WorkerRoster` or a pose flag |
| `AI_Human_C:StartAI` | BP | post (host) | Fires for workers too (filtered out of customers today). A hired worker appears here |
| `TaskBase:StartAssistant` | native, mostly from bytecode | read, not hooked | `CheckoutHost` already reads `Assistant` and refuses a client's claim on a worker's customer |
| `TrashItemBase:SetBeingCleaned`, `InteractableDecal:SetBeingCleaned`, `InteractableActor:AddEmployee` | native from bytecode | post (host) | Claims the host's workers make; lock targets for players later (`maintenance.md`, `shop.md`) |

## Randomness

All in `rng.md` under Workers:
- `Event_NewEmployee_C:RandomEmployees`: `KismetMathLibrary:RandomIntegerInRange`, which offers appear. Load, midnight, central shop level change. Host only.
- `Employee_Cash_C`, `Employee_Fuel_C`, `Employee_IceCreams_C` ubergraphs: `RandomFloatInRange` into `RandomTimeKamil` (work delay). Host only, with the worker AI.
- Native, unseen: `AICharacterBase:CalculateHappyAngry` with `FEmployeeStatByLevelStruct.HappyPercentChance` / `AngryPercentChance` (no Blueprint caller; probably when a worker serves a customer). Host only.
- No `RandomStream` in any worker class.

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Offers (`RandomEmployees`) | host (RNG) | Block `RandomEmployees`; show the host's `CurrentEmployee` (field mirror) |
| Hire | host | Block `Clicked Employee`; send the hire action with the class path. The host checks the offer and a free bed, runs the hire itself, then sends the result. The client replays it on its own copy (spawn the pawn and call `ShiftsManager:EmployeeHired`) so its PC tab and HUD list the worker |
| Fire, jobs, job on/off, shift, autopay, pay, pay all, resume | host | Block the widget event; send a schedule action. The host applies it through the same `ShiftsManager` natives and sends `WorkerRoster`; the client calls the same natives on its copy |
| Shift change | host | Mirror `CurrentShift`; the client's workers are frozen, so nothing else follows from it |
| Worker AI: job choice, target, claims, timing, moods | host (RNG) | Freeze the client's copies (block the job events) and pose them from the host |
| Work results (sales, fuel, stock moves, cleaning) | host | Get them through the owning system (shop, fuel, warehouse, maintenance), as for the host player |
| Wages, energy, XP, levels | host | Mirror the wallet (`MoneyState`) and the worker stats; never pay locally |
| Saving the roster and stats | host save only | Nothing (the client's save is guarded, `save.md`) |
| Which customer a worker serves | host | Already enforced on the host for clients' claims (`CheckoutHost`) |

## Generic pieces

- **Field mirror (covers):**
  - `Event_NewEmployee_C.CurrentEmployee`, `Target::Singleton` (one event instance per world): soft class paths export and import as text. No update function; `PC_Employe_C` rebuilds its cards from the field when the tab opens *(hypothesis: an open tab keeps the old cards until reopened)*.
  - `ShiftsManager.CurrentShift`, `Target::Singleton` (a world subsystem).
  - Worker stats once worker pawns are in `EntityRegistry` (`Target::Entities`, class `Employee_Base_C`): `CurrentMoneyEarned`, `TotalMoneyEarnedForSelf`, `TotalMoneyEarnedForPlayer`, `TotalWorkTime`, `TotalBreakTime`, `LeftCooldown`, `TotalHappy`, `TotalAngry`, `EmployeeSkills` (array of structs). This replaces a hand-written stats message.
- **Field mirror (doesn't cover):** `OwnedEmployees` and every `UEmployeeShift` field (runtime UObjects, not actors, so neither target finds them); energy (no reflected field).
- **Call forwarding (doesn't cover):** every `ShiftsManager` setter takes a `UEmployeeShift*` that won't import on the client, and `EmployeeHired` takes a runtime pawn. `NewShiftStarted` is called from C++ inside the hour tick, so a hook probably never sees it.
- **Custom module (`WorkerShare`):** worker ids and matching, the roster, the hire and schedule actions, freezing the client's copies, and poses.

## Sync design

Workers get ids from the entity id space and ride existing streams where they can.

| Message | Dir | Channel | Fields |
|---|---|---|---|
| WorkerRoster | host to all | reliable; on join and on any roster or schedule change | per worker: `u32 netId`, `string pawnClass`, `string pawnName`, `u8 index` (in `OwnedEmployees`), `u8 shift`, `bool autopay`, `u8 currentPriority`, per job slot (0 to 2) `u8 taskType`, `bool active` |
| AiTransforms (existing) | host to all | unreliable | Worker poses under their `netId`, as for customers |
| CustomerAnim / CustomerMontage (existing) | host to all | reliable | Worker montages (broom, register, nozzle, sitting) if their ids are accepted |
| Action "hire" (`ActionRequest`) | client to host | reliable | `entity` 0, args `string pawnClass`. Denied when the class is not offered or no bed is free. `ActionApplied` carries the new `netId` |
| Action "schedule" (`ActionRequest`) | client to host | reliable | `entity` = worker `netId`, args `u8 op` (job, jobActive, shift, autopay, fire, pay, payAll, resume), `u8 slot`, `u8 value` |
| Field mirror rows | host to all | reliable | `CurrentEmployee`, `CurrentShift`, worker stats (above) |
| WorkerEnergy | host to all | reliable, on change of a whole percent | `u32 netId`, `u8 percent`. Only if the schedule UI shows energy; the client sets it with `AddEnergy(delta)` |

Matching on join (shipped as `WorkerSpawn` and `WorkerGone` instead of the `WorkerRoster` row above, see "Implemented: workers on clients"): both machines load the same save, so `OwnedEmployees` is built in the same order *(hypothesis)*. The client pairs each roster entry with its own `OwnedEmployees[index]` and checks the pawn class; a mismatch is logged and that worker is respawned through the hire replay. If loaded pawns keep their saved `FSavedAICharacters.PathName`, the pawn name is a second check.

Freezing a client's copy: block the job ubergraphs listed under hook points while joined, and stop the behaviour tree and movement on the pawn's controller (shipped below; stopping the brain rather than unpossessing keeps it reversible). Poses will then come from `AiTransforms`.

### Implemented: frozen worker copies (no protocol change, `game/customers/WorkerFreeze`)

While a client is joined with `[Sharing] ShareCustomers` on (the same condition as `ClientAuthority`), its copies of the host's workers do nothing. They stand where the load put them; posing them from the host is later work.
- **Jobs:** the ubergraph of every `UEmployeeTask` Blueprint is skipped (`Employee_Cash_C`, `Employee_Fuel_C`, `Employee_Cleaning_C`, `Employee_RestockShelves_C`, `Employee_Garage_C`, `Employee_IceCreams_C`, `Employee_Home_C`, `Wait_C`; these eight are every subclass in the dump). That covers `InitializeTask`, `StartTask`, `TickObject`, `FinishBeginTask`, timers, delays, montage callbacks, and the native `TaskBase` parent calls the ubergraph makes. A job already running when the session starts stops at its next event.
- **AI:** once a second, each `Employee_Base_C` pawn's controller gets `Controller:StopMovement`, and its `BrainComponent` gets `BrainComponent:StopLogic` if `BrainComponent:IsRunning`. That stops the behaviour tree `AI_Human_C` runs and any move a job started before the freeze *(hypothesis: the behaviour tree moves workers at all)*.
- **Wages and work time:** `EmployeeTask:WorkTime` and `EmployeeShift:TryToPaySalary` are blocked as natives, which only works for calls through `ProcessEvent` *(hypothesis, see Hook points)*. If neither logs "skipped", wages may still run on the client's copies; the jobs being frozen doesn't stop a native per-minute charge.
- **Ending:** when the session ends, every brain it stopped that still exists gets `BrainComponent:RestartLogic`, and the job blocks lift. In the host's world a client keeps after leaving, the copies may or may not pick their jobs up again; nothing there is saved (`save.md`), and loading the client's own save spawns its own workers fresh, so they work normally.
- **Not covered:**
  - The seconds between the host's world loading and the session starting: the copies' jobs start then, so they may claim a shelf, a pump (`InteractableActor:AddEmployee`) or trash first. A pump claimed by a frozen copy stays closed to the client player (`FuelStation_Bp_C:CanBeInteractable` reads `GetCurrentEmployee`) *(hypothesis)*. The host's worker holds the same pump on the host, so the two mostly agree.
  - The client player's own actions in the PC's employee tabs (hire, schedule, pay, pay all) still run locally. Those need the hire and schedule actions above.
  - `Employee_Base_C`'s own ubergraph (widgets, VIP pause) still runs.

Log lines (subsystem `workers`, category `customers`): "client: the host's workers are frozen here; ...", "stopped the AI of N worker(s), M in all", "skipped <job> (<path>); later calls are skipped silently", and at the end "restarted the AI of N worker(s)" and "workers are no longer frozen".

### Implemented: workers on clients (message ids 218 and 219, `game/customers/WorkerShare`)

Every `Employee_Base_C` pawn on the host is a worker entity, whether the save had it or the host hired it mid-session. Clients show each one standing, walking and animating where the host's is, and a worker that goes away disappears. Hiring from a client is not covered. Same switch as the frozen copies (`[Sharing] ShareCustomers`).
- **Host:** `WorkerShare` lists the live `Employee_Base_C` pawns on the tick after `ShiftsManager:EmployeeHired` or `EmployeeFired` ran (post hooks) and every 2 s, gives each new one an id from the entity id space and broadcasts `WorkerSpawn` (class path, object name, `OwnedEmployees` index, pose, `fresh`). `fresh` is set for every pawn found after the session's first scan, so a hire reaches clients as fresh. A pawn that no longer exists sends `WorkerGone`, in the tick the 20 Hz pose send finds it gone. Joiners get the whole list from `on_join`, with the current pose and index. Poses go out as `AiTransforms` under the worker's id (position, rotation, hidden and `MovementType` flags; no car bits), from a second sender so customers and workers don't share a sequence. Montages and one-off animations reuse `CustomerMontage` and `CustomerAnim`: `CustomerShare` looks the id up through `also_animate`, so its existing hooks cover workers too.
- **Client pairing:** the class path decides the look (the concrete pawn classes are fixed per named worker, *hypothesis: no random look at spawn; the customers' path sends the class alone too*), so no look data is sent. A worker the host had at the join is first matched with a frozen copy from the client's own save so there is never a second one (`core/sync/WorkerPairing`): same class path only, then the same object name, then the same `OwnedEmployees` index, then the nearest. Classes are unique per worker (the offer list drops classes already hired), so the class alone usually settles it. *Hypotheses: the save puts the same class in both worlds; names and indexes may or may not agree.* The copy is moved and animated by the host's data and keeps its controller (the freeze keeps stopping it). Matching is retried every second.
- **Client replicas:** a worker with no copy is spawned by the same `ReplicaSpawner` and `WalkerReplicas` the customers use: `AutoPossessAI` is off before `BeginPlay`, so no controller or behaviour tree, and the pawn is in no `ShiftsManager` roster, so no job, wage or `TryToPaySalary` ever applies to it. The frozen job ubergraphs stay blocked as a second layer. A worker that was hired after the client joined (`fresh`) spawns at once. One that the host had at the join waits 15 seconds for its copy to load before a replica is spawned.
- **Fired or gone:** a replica is destroyed. A paired copy is only hidden (and its collision turned off), since the game's roster still points at it, and it is never paired again.
- **Roster index:** read from `ShiftsManager.OwnedEmployees` (`UEmployeeShift.Employee`) through the layout check; if the layout doesn't match the index is 255 and pairing falls back to name, class and place.
- **Not covered:** the client's PC employee tabs and HUD list (they read the client's own `OwnedEmployees`, so a worker hired mid-session isn't in them); schedule, shift, job and pay changes; worker stats (`CurrentMoneyEarned`, skills); energy; the sitting and sleeping poses at the caravan if they come from attachments or an animation state that isn't `MovementType` (*hypothesis: they come from montages or velocity-driven states*); a worker's interaction prompt and talk widgets on a replica (`Employee_Base_C`'s `BeginPlay` runs there, hypothesis: harmless); a client that joins and finds the host's workers still unspawned in its own world.

Log lines (subsystem `workers`): on the host "worker N announced: <class> (<name>), roster index I, K in all" and "worker N gone, K left"; on a client "host worker N (<class>, <name>), roster index I, hired this session|there at the join, K known", "host worker N paired with this game's own <name>", "host worker N gone, K left". A replica logs the customers' "customer N (<class>) shown" line.

### Implemented: worker stats, energy and shift (protocol 32 plus message id 225, `game/customers/WorkerStats`, field rows in `game/mirror/MirrorTables.cpp`)

A client sees the host's worker stats and the host's current shift. Switches: `[Sharing] CopyHostValues` for the rows, plus `ShareCustomers` for the workers they target. No new setting.
- **Where the stats live:** on the pawn (`AAICharacterBase`), not on `UEmployeeShift`. So the rows need no client roster; they attach to the same pawn the client already shows for the worker (its paired copy or its replica) and wait ("waiting for its object to exist here", logged once) while there is none.
- **Field rows:**
  - `current shift`: `Target::Singleton` on `ShiftsManager`, field `CurrentShift`, 1 s. Nothing in Blueprint reads the field (no bytecode list mentions it), so the native readers (`GetCurrentShift`, `CheckIfHasShiftConsent`, `CanAssignEmployeeShift`) see the written value and no refresh call is needed. `NewShiftStarted` and `CheckSetCurrentShift` are not called: the first would start and stop jobs on the client's frozen copies, and the hour tick that runs them is blocked there.
  - `worker stats`: new `Target::Workers`, class `Employee_Base_C`, 2 s: `CurrentMoneyEarned`, `TotalMoneyEarnedForSelf`, `TotalMoneyEarnedForPlayer`, `TotalWorkTime`, `TotalBreakTime`, `LeftCooldown`, `PremiumCooldown`, `TotalHappy`, `TotalAngry`, `EmployeeSkills`. These are what `WBP_ScheduleEmployee_C` reads (`CurrentMoneyEarned`, `LeftCooldown`, `PremiumCooldown`, `EmployeeSkills` level and experience, the pay and total labels). `Target::Workers` is the entity target for workers: they take ids from `WorkerShare`, not `EntityRegistry`, so `FieldMirror` asks a `WorkerLookup` (implemented by `WorkerShare`) instead. The widgets redraw from the game clock (`UpdateInfo` is bound to `GSSGameState.OnGameTimeUpdated`), so there is no update function *(hypothesis: the clock event fires on a client; `ClockShare` drives it)*.
- **Energy:** `WorkerEnergy` (id 225, host to clients, reliable): `u32 id`, `i32 energy`. The host reads `AICharacterBase:GetEnergy` (an `int32`; the schedule row's radial reads `GetEnergyPercent`, *hypothesis: the same value over `GetMaxEnergy`*) every 2 s and sends a worker's value when it changed; joiners get the last value of every worker. A worker at work loses energy every game minute, so only a change on its own is reliable: one within 3 s of the last is unreliable, and the value a worker rests on is sent once more reliable (`core::StreamSettle`). Each message carries the host's `seq`, and a client drops one older than the value it has. A client keeps the newest value per worker and calls `AICharacterBase:AddEnergy(host minus local)` on the worker's copy or replica until `GetEnergy` matches, trying again every 2 s while there is no pawn. The raw value is sent rather than a percent because the delta must be in `AddEnergy`'s own units *(hypothesis: `GetEnergy` and `AddEnergy` use the same unit, and `AddEnergy` doesn't clamp or refuse a refill)*. If either function can't be called, the system logs once and turns itself off.
- **Wire:** rows are sent by table index, so the two new rows need the protocol version bump that ships with this change. Wages and `WorkTime` stay blocked on clients, so a client's copy of a stat never moves by itself.
- **Not covered:** the schedule row itself (it reads a `UEmployeeShift`, which the client's roster provides); `*MoneyModify` skill multipliers (derived from `EmployeeSkills` by `UpdateSkillStats`, *hypothesis: the client's own copies already hold the saved values, but a level-up on the host won't update them*); the overhead 3D widget on the pawn (`WBP_OwnedEmployee_New_C`); and worker moods beyond the two counters.

Log lines (subsystem `mirror`): "sending current shift to clients" and "sending worker stats to clients" on the host, "copying ... from the host" on a client, then "current shift: applied the host's values" and "worker stats: applied the host's values" once each. Subsystem `workers`: "worker N energy was A, now B (host C)" once, then at verbose level.

## Open questions / next traces

- [ ] **Do workers show on a joined client?** *(hypothesis: a replica `Employee_Base_C` spawns and animates like a customer, and the save's copies pair by class)*. Host with Host tools: unlock employees, hire, then look from the client; log lines under "Implemented: workers on clients".
- [x] **When autopay pays.** At the shift change, natively (`2026-12-09_worker-shift-change.log`). `TryToPaySalary` is never seen.
- [ ] **What the client's copies do** *(hypothesis: they restock and clean the host's station and report it as the client's changes)*. Now that they are frozen, the same trace checks that nothing is left: no `AddProduct`, `RemoveSoftItem`, `SetBeingCleaned` or wage from the client after the session starts. Two instances, see "Trace: client copies".
- [ ] **Do both machines build `OwnedEmployees` in the same order, and do loaded pawns keep their saved names?** *(hypothesis: yes and maybe)*. The same client trace answers it from the instance names.
- [x] **Shift start hours:** 08:00 and 20:00 (`2026-12-09_worker-shift-change.log`).
- [ ] **Is the shift picker's index the `EShiftType`** (DAY 0, NIGHT 1)? The trace didn't print the argument. And should the host check `CanAssignEmployeeShift` for a client's shift change (the game only allows it while the worker rests)?
- [ ] **Does turning autopay on pay the owed wage?** The first toggle showed a minus animation with no hooked `AddMoney`.
- [x] **Schedule buttons and hiring cost** (`2026-12-09_worker-hire-schedule.log`): premium, pay, and the shift alert; hiring is free. The rest (autopay, fire, the reroll on load) is in `2026-12-09_worker-hire-schedule-2.log`.
- [ ] **Does `CanAssistant` refuse a customer whose task already has an `Assistant`?** Not answered: the player is refused earlier, at the building's use check (`2026-12-09_worker-cash-fuel.log`). Needs a co-op case: a client serving at a register a host worker also staffs.
- [ ] Are worker moods rolled in `CalculateHappyAngry` on each service *(hypothesis)*? Host-only either way once workers are frozen on clients, so it only matters for the stats.
- [ ] Do workers stop for a VIP (`Employee_Base_C` reads `VIPSubsystem.CurrentVIP`)? Host-only behaviour; no sync impact beyond poses.

### Trace requests for Joel

All on the host's own game (single player) unless stated. GSSTracer reads its INI once at start, so edit `[Params] Functions` (and `[Baseline] Keep` where given) before launching. Don't press F3 in these traces, or add the functions to `Keep` first. Note the in-game clock when you start.

**Trace: wages** (done: `research/traces/2026-12-09_worker-wages.log`)
1. Load a save with at least one hired worker on the current shift with a job (Cleaning or Cash), autopay on. Note the wallet.
2. F2 to start. Wait two full game hours (about 2 real minutes) without touching anything.
3. Open the PC, Employees, schedule. Note the worker's owed wage. Turn autopay off, close the PC and wait one more game hour.
4. Open the schedule again and press the worker's pay button, then "Pay all". Note the wallet after each.
5. F2 to stop.
- `[Params] Functions`: `:WorkTime;:TryToPaySalary;:AddMoney;:SubtractMoney;:AddMoneyInventory;:AddEnergy;:SetEmployeeAutopay;:NextShiftStartsCheck;:AddReasonToStopTask;:RemoveReasonToStopTask`
- `[Baseline] Keep`: add `:WorkTime;:TryToPaySalary`
- Answers: whether `EmployeeTask:WorkTime` and `EmployeeShift:TryToPaySalary` show up at all (they do only when called through `ProcessEvent` or bytecode), at what time, and what an unpaid worker does.

**Trace: hire and schedule** (done: `research/traces/2026-12-09_worker-hire-schedule.log` and `2026-12-09_worker-hire-schedule-2.log`)
1. Load a save with a free caravan bed and money. F2 to start.
2. Open the PC, Employees, hire tab. Note the offered names. Hire one. Note the wallet.
3. Schedule tab: set its first job to Cleaning, tick and untick the second job, set the shift to NIGHT and back to DAY, toggle autopay twice. Wait 5 s between each and say which you did when.
4. Press each of the other buttons on the row once, slowly, noting the order (pay, rest, reset, whatever they are).
5. Fire the worker and confirm. Close the PC. F2 to stop.
6. Then F5, F9, open the hire tab and note whether the names changed.
- `[Params] Functions`: `:RandomEmployees;:Clicked Employee;:SpawnAICharacterSynchronously;:EmployeeHired;:CreateSetEmployeeShift;:AddOwnedEmployee;:AddOwnerCharacter;:AssignNewEmployeeTask_byTaskEnum;:SetAssignedTaskActivationPossibility;:SetEmployeeAssignedShift;:SetEmployeeAutopay;:EmployeeFired;:RemoveFiredEmployeeByRef;:DestroyCharacter;:ResetEmployeeLocation;:AddMoney;:SubtractMoney;:AddEnergy`
- Answers: the hire and fire order, whether hiring costs anything, which `BndEvt__` handler belongs to which button, and the reroll on load.

**Trace: shift change** (done: `research/traces/2026-12-09_worker-shift-change.log`)
1. Two workers with jobs: one on DAY, one on NIGHT. F2 to start at any hour and record one whole game day (about 24 real minutes), standing still.
2. F2 to stop.
- `[Params] Functions`: `:NextShiftStartsCheck;:CheckSetCurrentShift;:NewShiftStarted;:ShiftStarted;:ShiftFinished;:GoHome;:ResetSpecificShiftEmployeesStamina;:AssignNewTask;:AddNewTask;:TryToPaySalary`
- Answers: the two start hours, and what runs at each.

**Trace: cashier and pump worker** (done: `research/traces/2026-12-09_worker-cash-fuel.log`)
1. A worker on Cash. F2. Let two customers check out with the worker. While the worker serves a third, press E on the register.
2. Put the worker on Fuel and let one car fill up; while it fills, try to take the nozzle. F2 to stop.
- `[Params] Functions`: `:CanAssistant;:StartAssistant;:StopAssistant;:AddItemToGroup;:FinishCashGame;Task Result;:AddMoney;:FinishFuelMiniGame;:CalculateHappyAngry`
- Answers: whether worker sales pay through `Task Result`, and whether a player can take a worker's customer.

**Trace: client copies** (two instances; `research/traces/YYYY-MM-DD_client-workers.log` from the client and `YYYY-MM-DD_host-workers.log` from the host, plus both GSSCoop logs)
1. Host save with three workers on the current shift: one restocking, one cleaning, one on the register. Empty a shelf a little and drop some trash first.
2. Start GSSTracer recording on both (F2), then join. The client stands near the shelves for 3 minutes without doing anything.
3. F2 on both, then leave.
- `[Params] Functions` (both): `:AddProduct;:RemoveSoftItem;:SetBeingCleaned;:EmptyTrash;:StartAssistant;:WorkTime;:TryToPaySalary;:SubtractMoney;:EmployeeHired;:LoadEmployees`
- Answers: whether the client's workers restock, clean and pay wages (and whether the host log shows shelf, warehouse or money changes from player 2 that the client player never made), and whether worker pawn names match on both sides.

## Sources

- Traces: `research/traces/2026-12-01_midnight-day-rollover.log` (lines 1003-1007), `2026-12-02_continue-from-menu.log` (lines 3281-3287, 3555-3556), `2026-12-02_item-drop-throw-litter.log` (lines 107-110).
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`):
  - `GSS2.hpp`: `UShiftsManager`, `UEmployeeShift`, `UEmployeeShiftsHelper`, `UEmployeeTask`, `UEmployeeTasksDataAsset`, `UTaskBase`, `AAICharacterBase`, `AInteractableActor`, `ACaravan`, `AGSSWorldSettings`, `UGlobalEventSubsystem`, `UGSSSaveGame`, `UGSSFunctionLibrary`, `FSavedEmployee`, `FSavedAICharacters`, `FAssignedTasksInfo`, `FEmployeeSkill`, `FEmployeeStatByLevelStruct`, `FEmployeeTaskInfo`, `FShiftsAvailable`, `FTaskStopReason`, `FCamperStruct`
  - `GSS2_enums.hpp`: `EShiftType`, `EEmployeeTask`
  - BP headers: `Employee_Base.hpp`, `Employee_Cash.hpp`, `Employee_Fuel.hpp`, `Employee_Cleaning.hpp`, `Employee_RestockShelves.hpp`, `Employee_Garage.hpp`, `Employee_IceCreams.hpp`, `Employee_Home.hpp`, `Event_NewEmployee.hpp`, `PC_Employe.hpp`, `WBP_ScheduleEmployee.hpp`
- UHT (`UHTHeaderDump/GSS2/Public/`): `EmployeeShift.h`, `ShiftsManager.h`, `EmployeeTask.h` (which functions are `BlueprintCallable`)
- Bytecode (`bytecode/`): `Event_NewEmployee_C`, `PC_Employe_C`, `WBP_Employee_C`, `WBP_ScheduleEmployee_C`, `WBP_OwnedEmployee_New_C`, `WBP_NextEmployeeTimer_C`, `Employees_hud_WBP_C`, `Employee_Base_C`, every `Employee_*_C` job, `Caravan_Base_C`, `FuelStation_Bp_C`, `CashShop_BP_C`, `GoToCash_C`
- Mod: `mod/GSSCoop/src/game/customers/ClientAuthority.cpp`, `CustomerActors.cpp`, `game/shop/checkout/CheckoutHost.cpp`, `game/economy/StatsShare.cpp`, `game/mirror/MirrorTables.cpp`, `core/session/Actions.h`
- Related docs: `customers.md`, `save.md`, `shop.md`, `fuel.md`, `maintenance.md`, `money.md`, `time.md`, `rng.md`, `stats.md`, `building.md`

## Implemented: hiring and the schedule on clients (message 220, actions 140 and 141, `game/customers/WorkerPlans*`)

Not tested in game yet. Same switch as the worker copies (`[Sharing] ShareCustomers`). Everything here is read from the dumps, not traced, so each guess is listed.

**Offers.** `RandomEmployees` is blocked on clients (`ClientAuthority`, which also covers the load and level-change rolls), and `Event_NewEmployee_C.CurrentEmployee` is a row of the field mirror (`worker offers`, a singleton, soft class paths as text). The hire tab builds its cards from the field when it opens, so a tab that is already open keeps the old cards until it is reopened *(hypothesis)*.

**Hire.** A client's hire card (`WBP_Employee_C`, or the gamepad path, both end in `PC_Employe_C:Clicked Employee`) is blocked and sends action 140 with the card's pawn class path. The host checks that the class is on its offer list, then replays the click on its own `PC_Employe_C` widget: it finds the card in `ArrayEmployee` with that class and calls `Clicked Employee(card)`. That is the game's own hire (bed, spawn, `EmployeeHired`, `StartAI`, removing the offer), so no rule is copied. The host then reads the offers again: if the class is still there, the hire failed (no free bed, *hypothesis*) and the client gets `Denied`. The new pawn reaches the client through `WorkerSpawn` (fresh) and the roster. Limit: it needs the host's PC hire tab to have built its cards. If the widget or card doesn't exist the host logs "the host's PC hire tab has no card" and refuses; trace request A tells whether that happens.

**Roster (message 220 `WorkerRoster`, host to clients, reliable).** The host polls twice a second and sends the whole list when it differs from the one last sent (wage owed counts only when it moves by 1 or more), and to joiners. What only drifts as the workers work (the wage owed growing, `priority` switching between a worker's jobs) waits until 5 s after the last roster, since each one is the whole list; a shift, autopay or job change, a worker hired or gone and a wage paid go at once. One `WorkerPlan` per `OwnedEmployees` entry whose pawn `WorkerShare` announced: `id`, `shift`, `autopay`, `priority`, `owed` (`CurrentMoneyEarned`), and up to two `WorkerJob` (`EEmployeeTask`, active flag, the job class path from `FAssignedTasksInfo.Task`).

The client keeps the latest roster and applies it once a second (`WorkerPlanApply.cpp`). For each worker whose pawn it has (a paired copy or a replica):
- **No entry in `OwnedEmployees`** (a replica, or the host's copy never loaded): it calls `ShiftsManager:EmployeeHired(pawn)` once. That is what builds the `UEmployeeShift`, adds it to `OwnedEmployees` and fires `OnEmployeHired` (the HUD list), so the schedule tab, which reads `OwnedEmployees`, lists it. *Hypotheses to check in the log: it doesn't start a job on a pawn with no controller (the job ubergraphs are blocked anyway), and it doesn't take money (the wallet watcher would send that as a `MoneyDelta`).*
- **Settings:** the differences are written straight into the `UEmployeeShift` bytes (`AssignedShift`, `bAutopay`, `CurrentTaskPriority`, `EmployeeTasks` type, active flag and job class) and the pawn's `CurrentMoneyEarned`, not through the schedule setters, because those start jobs on the pawn. A job slot the array has no room for is not made (logged).
- **Fired or gone:** `WorkerShare` calls back with the pawn just before it retires or destroys it, and `ShiftsManager:EmployeeFired(pawn)` runs on it, so the entry leaves the roster and the HUD while the pawn still exists. An entry whose pawn is already dead is taken out of the array by hand.

**Schedule, fire, pay, resume.** These `WBP_ScheduleEmployee_C` and `WBP_OwnedEmployee_New_C` handlers are blocked on clients and send action 141 (entity = worker id; `op`, `slot`, `value`): the first and second job pickers (and their gamepad events), the two job checkboxes, the shift picker (the combo box's selected index, 0 day and 1 night *(hypothesis: the index is the `EShiftType`)*), the autopay checkbox, `OnClickedYes` (fire), the three pay buttons, `ResumeWork`, and the PC's pay all button. Picker events the code raised itself (`ESelectInfo::Direct`, fired when the row builds its options) are dropped without a request, and a call that changes nothing against the roster is not sent. The job picker's text is turned into the `EEmployeeTask` with the row's own `TaskNameToEnumx` list.

The host checks the call (`check_schedule`: a job slot can't repeat the other slot's job, the second slot can't be filled before the first) and runs it:
- job: `ShiftsManager:AssignNewEmployeeTask_byTaskEnum` (active flag kept) or `RemoveTask`; job on or off: `SetAssignedTaskActivationPossibility`; shift: `SetEmployeeAssignedShift`; autopay: `SetEmployeeAutopay`; fire: `EmployeeFired(pawn)`, refused while the worker is owed wages, as the game does.
- pay, resume and pay all replay the same widget handler on the host's own widget (the three pay handlers by their button, `ResumeWork` on the worker's owned card, the pay all handler on `PC_Employe_C`), so the wallet is the host's, which money sync already carries. They need the host's tab to have been built, like the hire.
- The roster goes out within half a second and the client's tab follows. The shift setter doesn't call `EmployeeShift:ShiftStarted` the way the widget does; the worker takes the new shift at the next hour check.

Log lines (subsystem `workers`): client "hiring and the schedule go through the host...", "the host accepted: <what>", "the host refused (N): <what>" (also a toast), "worker N added to this game's roster", "worker N: shift S, autopay ..., jobs T+/T-, owed X", "a fired worker was taken off this game's roster"; host "hired <class> for a client", "worker N: a client changed op O slot S to V", "refused: <why>", "roster sent: N worker(s)".

**Not covered:**
- The host's own already-open PC tabs don't redraw when a client changes something (they read the data when they open).
- A client's open schedule row isn't redrawn when the roster changes it (it keeps what its player picked until the tab is reopened); a refused change leaves the client's picker as picked.
- Blocking the picker events that the code raised itself skips what the row does when it builds (enabling a checkbox, filtering the other picker); some controls may look disabled on a client. *(Hypothesis; trace request A.)*
- Worker stats on the tab (skills, levels, energy) come from the pawn, which on a replica holds defaults. Only the wage owed is sent.
- Clearing the second job: the picker's "no job" text isn't in `TaskNameToEnumx`, so it logs the text and sends nothing.
- Pay, resume and pay all fail while the host's tab isn't built.
- Gamepad navigation was not read in detail; only the events that end in the same handlers are covered.

### Trace requests for Joel (hiring and the schedule)

**Trace A: the host's PC widgets** (single player, `research/traces/YYYY-MM-DD_worker-widgets.log`). F2, load a save with Employees unlocked and a free bed, do not open the computer for 30 s, then open it, open the hire tab and hire one worker, open the schedule tab and change a job, the shift and autopay, close the computer and wait 10 s, reopen it, F2.
- `[Params] Functions`: `:RefreshEmployWorker;:Clicked Employee;:EmployeeHired;:AddOwnedEmployee;:CreateSetEmployeeShift;:Construct;:Destruct;:AssignNewEmployeeTask_byTaskEnum;:SetEmployeeAssignedShift;:AddMoney;:SubtractMoney;:StartAI;:AssignNewTask;:ShiftStarted`
- Answers: whether `PC_Employe_C` exists before the first open and after closing (the host's replay depends on it), whether `EmployeeHired` takes money or starts a job at hire, and which pickers and checkboxes run at row build.

**Trace B: wages** (the one in "Trace requests for Joel" above). It decides whether a client's `EmployeeHired` and the blocked `TryToPaySalary` can ever charge the client's wallet.
