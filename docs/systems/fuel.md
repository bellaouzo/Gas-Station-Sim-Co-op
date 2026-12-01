# Fuel pumps

> **Status:** draft.
> **Sources:** `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (9.68-11.6 s), dump build `research/dumps/build-22000268`.

## Summary

Covers the pump nozzle (pick up / put down; who holds which pump), the fuelling minigame on a customer car (amount, payment), the station's fuel tank and how it is refilled (PC order → delivery truck), the fuel sell price, and the fuel employee.
In co-op every player sees the same pumps, tank and price. Two players must not hold the same nozzle. The tank, the price and the money a fill-up earns must be decided once, on the host.
Trace 1 only covers picking up and putting down the nozzle. Everything after that point comes from the headers, and anything inferred from them is marked *(hypothesis)*.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AFuelStation` (`/Script/GSS2.FuelStation`) → `FuelStation_Bp_C` (`/Game/Blueprints/Buildings/FuelStation/FuelStation_Bp`) | native → BP | The pump. It owns the nozzle (`Pistolet` child actor), the fuelling speed, the minigame result and the jerry-can slot |
| `AFuelPistolBase` → `FuelPistol_C` (`.../FuelStation/FuelPistol`) | native → BP | The nozzle. `PistolUse` / `PutDownPistol`, `PistolUser`, the car's fuel cap it is in, and starting/stopping the minigame |
| `AFuelEnter` → `FuelEnter_00_C` → `FuelEnter_<Car>_C` (`/Game/Blueprints/Vehicles/VehicleParts/FuelEnters/`) | native → BP | A car's fuel cap (a vehicle part, one BP per car model). It holds `FuelMinigameWidgetClass` |
| `UFuelMinigameWidget` → `FuelMiniGame_C` (`/Game/Blueprints/Widgets/MiniGames/FuelMiniGame`) | native → BP | The fuelling minigame UI: `CurrentFuel` / `TargetFuel` |
| `WBP_FuelBeforeTanking_C`, `WBP_FuelStatus_C`, `MiniGames_Tutorial_C` | BP widgets | The HUD shown while holding the nozzle, including the tank gauge (`Fuel_Slider`, `ALARM_ANIMATION(EFuelState)`) |
| `AFuelPriceBoard` → `FuelPriceBoard_BP_C` (`/Game/Blueprints/TrafficSystem/`) | native → BP | The price sign, plus a price-setting minigame (`FromWorld` / `FromPC`). It can open or close all stations |
| `UTrafficManagerSubsystem` | native | **Holds the sell prices**: `FuelSellPrices`, `SetFuelSellPrice`, `OnFuelPriceUpdated`. The price feeds into traffic (`GetCurrentFuelPriceTrafficImpact`) |
| `UDA_FuelData` (via `AGSSWorldSettings.VehiclesFuelData`) | data asset | Per fuel type: min, max and default sell price, and the buy-price curve |
| `UPC_FuelOrder` | native widget | The PC tab for ordering fuel (100 / 200 / 500 buttons, today's cost) |
| `UAddGasStationFuelGameAction` | native GameAction | `FuelToAdd`. Probably how a delivery or upgrade adds fuel to the tank *(hypothesis)* |
| `FuelMagazine_C`, `FuelWheel_C`, `GoToFuelMagazine_C` (`.../FuelStation/`, `/Game/Blueprints/AI/Humans/Task/`) | BP | The station tank building and its valve wheel, plus the AI task that pours delivered fuel into it *(hypothesis)* |
| `Delivery_NBM_Gasoline_v3_C`, `OilTruck_BP_C`, `00_Vehicle_C:IsFuelDeliveryTruck` | BP | The fuel delivery driver and truck |
| `UTakeFuel_C` (`/Game/Blueprints/AI/Humans/Task/TakeFuel`) | BP AI task | The customer's "wait at the pump" task, including the queue (see `customers.md`) |
| `UEmployee_Fuel_C` (`/Game/Blueprints/AI/Humans/Employees/Employee_Fuel`) | BP `UEmployeeTask` | The fuel attendant employee |
| `AJerryCan` → `PickUpItem_JerryCan_C` | native → BP | A portable can. It is filled at the pump (`FuelStation_Bp_C.JerryCan`, `PutJerryCan`) |
| `UFuelCarsObjective`, `UReachFuelCapacityObjective`, `URefuelJerryCanObjective` | native | Quest objectives, driven by `UGlobalEventSubsystem` events |
| `UEconomyTracker` (`FuelManaged`, `FuelSold`, `FuelBought`) | native | Economy stats |
| Out of scope (DLC): `ABoatFuelDeliveryWheel`, `AFuelPistolMagazineBase.UsePistol`, `UWaterVehicleFuelMiniGame`, `UAirportFuelMinigameWidget`, the `AFuelStation` water and airport user setters | native | Boat and airport fuelling. These follow the same pattern and get handled later |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AFuelPistolBase.PistolUser` (BP also has `FuelPistol_C.User`) | `APawn*` | Who holds this pump's nozzle | `PistolUse` / `PutDownPistol` |
| `FuelStation_Bp_C.PistolInUse` | bool | The nozzle is out of its holster | `OnPistolUserchanged(bool)` |
| `AFuelPistolBase.CurrentylUsedFuelEnter` (sic), `FuelPistol_C.Fuel Enter` | `AFuelEnter*` | Which car's fuel cap the nozzle is in | nozzle inserted / removed *(hypothesis)* |
| `AInteractableActor.GetCurrentUser()` / `GetCurrentEmployee()` | getter | The game's own "who is using this pump" | derived from the fields above *(hypothesis)* |
| `AFuelStation.FuelType` | `EFuelMagazine` (`GAS_STATION`, `AIRPORT`) | Which tank this pump draws from | placement |
| `AFuelStation.CurrentFuelSpeed`, `bIsHoldingSpace`, `SuccessTolerance` | float, bool, float | Flow rate (`CalcFuelSpeed`), space-held boost, how close counts as a hit | during the minigame |
| `AFuelStation.CurrentMoney` | float | Money accumulated by the current fill *(hypothesis)* | during the fill, `OnExtraMoney` |
| `FuelMiniGame_C.CurrentFuel`, `TargetFuel`, `FuelMultiply`, `IsFueling`, `FinishedMinigame` | float, bool | How much has been pumped, the customer's target amount, and the minigame state | per tick while fuelling |
| `AAICharacterBase.FuelAmount` | float | Fuel the customer wants *(hypothesis: the source of `TargetFuel`)* | customer spawn (host RNG) |
| `UInventoryComponent.CurrentFuelCapacity` / `MaxFuelCapacity` / `FuelState` | float, float, `EFuelState` (`IsOk`, `NoOk`, `NoFuel`) | **Station tank level.** It probably lives on `AGSSGameState.ProductsInventory` *(hypothesis)*. `WBP_FuelBeforeTanking_C.CurInventory` points at it | `AddFuel`, `GetAndRemoveFuelFromInventoryInDeltaTime` |
| `AGSSGameState.AirportFuel` | float | Airport tank (DLC) | airport fuelling, orders |
| `UTrafficManagerSubsystem.FuelSellPrices` | `TArray<FFuelSellPriceData{FuelType, FuelSellPrice}>` | **Price per unit** charged to customers | `SetFuelSellPrice` |
| `AFuelPriceBoard.CurrentDisplayPrice`, save `FuelBoardDisplayPrice` | float | The price shown on the sign | price change |
| save `FuelToDelivery` / `AirportFuelToDelivery` | float | Fuel ordered but not yet delivered | `UPC_FuelOrder:TryOrderFuel`, delivery arrival |
| `UPC_FuelOrder.AmountToOrder`, `TodayCost`, `MagazineType` | float, float, enum | The order being prepared in the PC UI | UI clicks (local) |
| `AGSSGameState.FuelEarnedMoney`, `FuelSpendMoney` (`AddFuelMoney`) | float | Fuel profit and loss stats | sale, order |
| `AGSSGameState.FuelStrike`, `FuelLast`, `NumberOfFuelRecords`, `MinFuelRecordVal`, `FuelingTuTDone` | int, float, bool | Minigame streak and records, tutorial flag | end of minigame |
| `AGSSGameState.JerryCanFuel`, `AJerryCan.MaxFuel` | float | Jerry-can contents | `SetFuel`, `USetJerryCanFuelGameAction` |
| `UEmployee_Fuel_C.FuelStation`, `Customer`, `CurrentlyFueling`, `bCarFueled` | refs, bool | The employee's current pump and car | employee task tick |

## Flow

Trace 1, a player picks up a nozzle and puts it back without fuelling. The car at the pump is an `AmericanPickup_BP_C` whose customer is running `TakeFuel_C`.

1. (9.684 s →, per frame, muted at >15/s) `FuelStation_Bp_C:CanBeInteractable` (S) → `InteractableActor:GetCurrentEmployee` (N); then `FuelStation_Bp_C:GetInteractionName` (S). This is the look-at prompt and stays local.
2. (10.834) `PlayerCharacter_BP_C:Action_LPM_Pressed` → `ForceTraceLine` → `FuelStation_Bp_C:SimpleInteraction` (S) → `Item:SimpleInteraction` (N) → `InteractableActor:GetCurrentUser` ×2 (N). This looks like a free-pump check *(hypothesis)*.
3. → `FuelPistol_C:PistolUse` (S), which leads to:
   - `GSSCharacterBase:SetHandleActor` (N) → `GSS_PlayerOverlay:UpdateHandleActor`, `GSS_InteractionManager:OnHandleActorUpdated`. The nozzle becomes the held "handle actor" (see `interaction.md`).
   - → `FuelStation_Bp_C:OnPistolUserchanged` → `PistolUserChanged` (S).
   - → HUD: `WBP_KeyBindedAction`, `WBP_PressInTutorial`, `WBP_PressForTutorial`, `MiniGames_Tutorial_C:Construct` (+ `GSS_NewHud:AddToOtherWidgets`), `WBP_FuelStatus_C:Construct`, `WBP_FuelBeforeTanking_C:Construct` → `MinigameTutorialWidget:FillTutorialInfo`, `UpdateOnGamePad`, `UpdateOnFuelStatus`, `ActionManagerSubsystem:GetUnlockableUIState`.
   - → `TaskBase:StartAssistant` (N) on the customer's `TakeFuel_C`. The waiting customer learns that a player is serving them.
4. (10.834-11.5, every tick, muted at 10.917) `InteractableActor:GetCurrentUser` ×2 → `FuelEnter:GetVehicleInventory` (N, on `FuelEnter_AmericanPickupBP_C`) → `FuelEnter_00_C:ShowFuelEnter` (S) → `FuelStation_Bp_C:IsNotInStationRange` (S). This is a hose-range check and highlights the nearby car's fuel cap. The tick owner is muted, probably `FuelPistol_C:ReceiveTick` *(hypothesis)*.
5. (10.951) `Action_LPM_Released`. Nothing fuel-related happens.
6. (11.501) `Action_LPM_Pressed` → `ForceTraceLine` → `FuelStation_Bp_C:SimpleInteraction` → `Item:SimpleInteraction` → `FuelPistol_C:PistolUse` → `FuelPistol_C:PutDownPistol` → `SetHandleActor` (now empty) → `OnPistolUserchanged` → `PistolUserChanged`. Then the HUD is torn down (`WBP_FuelBeforeTanking_C:Destruct`, `MiniGames_Tutorial_C:Destruct`, `GSS_NewHud:RemoveFromOtherWidgets`, ...) and `TaskBase:StopAssistant` runs on `TakeFuel_C`.

**Not traced yet.** This expected order comes from the header names only *(hypothesis)*:
- The nozzle goes into the fuel cap: `FuelEnter_00_C:SimpleInteraction` → `AFuelPistolBase:StartMiniGame` → the `FuelMiniGame_C` widget is created.
- Each tick: `AFuelStation:CalcFuelSpeed` and `GetAndRemoveFuelFromInventoryInDeltaTime(dt, Inventory, mult)` → `UInventoryComponent:OnFuelUpdated`.
- Holding SPACE gives `TurboSpeed`.
- On release or `StopFuel`: `AFuelStation:FinishFuelMiniGame(SpentFuel, TargetFuel)` → payment (`AddFuelMoney`, `UEconomyTracker:FuelSold`, `OnExtraMoney`?) → `UGlobalEventSubsystem.OnCustomerCarFueled` → the `TakeFuel_C` task finishes.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `FuelPistol_C:PistolUse` (S) | pre | **Client:** block and send `PumpUseRequest` (pick-up) or `PumpRelease` (when `PistolUser` is already us). **Host:** for a local player, take the lock first |
| `FuelStation_Bp_C:OnPistolUserchanged` (S) | post | **Host:** broadcast `PumpState` (user, in-use). Clients apply it to the remote pump: set `PistolUser` to the puppet and attach the nozzle to the puppet's hand |
| `FuelPistol_C:PutDownPistol` (S) | post | Release the lock. Also needed when a player disconnects while holding a nozzle (host-side force put-down) |
| `InteractableActor:GetCurrentUser` (N) | post | Fallback lock: return the remote puppet so that the game's own `CanBeInteractable` refuses the pump *(hypothesis: the BP checks it)* |
| `AFuelPistolBase:StartMiniGame` / `StopMiniGame` | post | Mark a pump as "fuelling car X"; drive `FuelingProgress` |
| `AFuelStation:GetAndRemoveFuelFromInventoryInDeltaTime` (N) | pre | **Client:** suppress it, or let it run only for display and overwrite with the host's `TankLevel` |
| `AFuelStation:FinishFuelMiniGame` (N) | pre/post | **Client:** send `FuelingFinished(spent, target)`. **Host:** run it and broadcast the result and money. **The key hook for payment** |
| `UInventoryComponent:AddFuel` / `OnFuelUpdated` (N) | post | **Host:** broadcast `TankLevel` (throttled) |
| `UTrafficManagerSubsystem:SetFuelSellPrice` (N) | pre/post | **Client:** send a request. **Host:** broadcast `FuelPrice`. Its `ActionInstigator` argument may identify the player |
| `UPC_FuelOrder:TryOrderFuel` / `UGlobalEventSubsystem.OnFuelOrdered` | pre / post | **Client:** send `FuelOrderRequest`. **Host:** pay, spawn the truck, broadcast |
| `UAddGasStationFuelGameAction` (execution path unknown) | post | A possible single choke point for tank refills *(hypothesis)* |
| `UEmployee_Fuel_C:TickObject` / `RemoveFuelFromInventory` | pre | **Client:** suppress it, because employees run on the host only |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Pump lock (who holds which nozzle) | **host-arbitrated**, first request wins | Wait for `PumpUseGranted` before `PistolUse` runs. If denied, show "in use" |
| Nozzle visuals for remote users | owner's input, relayed by the host | Attach the nozzle and cable to the puppet; no gameplay |
| Minigame input (hold or release) | **client that holds the nozzle** (the skill input is local) | Run the minigame locally and stream `FuelingProgress` |
| Fuel actually dispensed and money earned | **host** (validates `spent ≤ tank`, the right car, sanity limits) | Send `FuelingFinished`. Apply the host's `FuelingResult` |
| Station tank level | **host-owned** | Suppress local drains and refills; apply `TankLevel` |
| Fuel sell price | **host-owned** (any player may request it) | Send `FuelPriceRequest`; apply `FuelPrice` |
| Buy price / daily curve (`GetFuelBuyPrice(Type, DayOffset)`) | host (depends on the synced day) | Read-only |
| Fuel order and delivery truck | **host** | Send `FuelOrderRequest`. The truck replicates as an AI vehicle (`customers.md`) |
| Customer target amount (`FuelAmount`, `TargetFuel`) | **host** (spawn RNG) | Receive it with the customer spawn |
| Fuel employee | **host** | Pump AI is suppressed; see the pump via `PumpState` (employee as user) |
| Minigame records (`FuelStrike` etc.) | host save *(open: per-player?)* | Display only |

## Sync design (draft)

Pump ids: placed pumps may share object names across machines (`FuelStation_Bp_2`) *(hypothesis)*. Built pumps need the shared entity-id scheme from `interaction.md`.

| Message | Dir | Channel | Fields |
|---|---|---|---|
| PumpUseRequest | C→H | reliable | `u32 pumpId`, `u8 playerId` |
| PumpUseGranted / PumpUseDenied | H→C | reliable | `u32 pumpId`, `u8 holderId` (deny reason = current holder) |
| PumpRelease | C→H | reliable | `u32 pumpId` |
| PumpState | H→all | reliable | `u32 pumpId`, `u8 holderId` (0xFF = none, 0xFE = employee), `u32 carId` (fuel cap in use, 0 = none) |
| FuelingStart | C→H, H→all | reliable | `u32 pumpId`, `u32 carId`, `f32 targetFuel` |
| FuelingProgress | owner→H→all | unreliable-sequenced, 10 Hz | `u32 pumpId`, `f32 currentFuel`, `u8 flags` (turbo) |
| FuelingFinished | C→H | reliable | `u32 pumpId`, `u32 carId`, `f32 spentFuel`, `f32 targetFuel` |
| FuelingResult | H→all | reliable | `u32 pumpId`, `u32 carId`, `f32 spentFuel`, `f32 moneyEarned`, `u8 rating` *(hypothesis: some score exists)* |
| TankLevel | H→all | reliable, on change, throttled to 2 Hz | `u8 fuelType`, `f32 current`, `f32 max`, `u8 fuelState` |
| FuelPriceRequest | C→H | reliable | `u8 fuelType`, `f32 newPrice` |
| FuelPrice | H→all | reliable | `u8 fuelType`, `f32 sellPrice`, `f32 boardDisplayPrice` |
| FuelOrderRequest | C→H | reliable | `u8 fuelType`, `f32 amount` |
| FuelOrderResult | H→all | reliable | `u8 fuelType`, `f32 amount`, `f32 cost`, `f32 pendingDelivery`, `u8 ok` |
| JerryCanFuel | H→all | reliable | `u32 itemId`, `f32 fuel` |

Join-in-progress needs a snapshot: every `PumpState`, both `TankLevel`s, `FuelPrice`, and the pending deliveries.

## Open questions / next traces

- [ ] **Trace: a full fill-up with payment.** Customer arrives → nozzle → fuel cap → minigame (with turbo) → finish → money → customer leaves. This confirms `StartMiniGame`, `FinishFuelMiniGame`, the per-tick drain, where money is added, and `OnCustomerCarFueled`.
- [ ] Is payment immediate at `FinishFuelMiniGame`, or does the customer pay at the cash desk afterwards (`AFuelStation.CurrentMoney`, `OnExtraMoney`, `GetMoneyFromJoe`)? This is the **biggest unknown**.
- [ ] **Trace: ordering fuel on the PC.** `UPC_FuelOrder` → truck spawn (`OilTruck_BP`?) → `GoToFuelMagazine_C` → `FuelWheel_C` interaction → `AddFuel` / `UAddGasStationFuelGameAction`. Does the player have to turn the wheel?
- [ ] **Trace: changing the price.** World and PC modes of `FuelPriceBoard_BP_C`, the confirmation popup, `SetFuelSellPrice`'s instigator. Does the price take effect immediately or on the next hour (`UpdateHourText`)?
- [ ] Which `UInventoryComponent` is the station tank? Read `CurInventory` at runtime with CoopProbe.
- [ ] Does `GetCurrentUser` read `PistolUser`? If so, setting it to a puppet gives a free lock.
- [ ] Is `FuelStation_Bp_N` naming stable across machines with the same save? Do built pumps spawn at runtime?
- [ ] Trace a jerry-can fill and the fuel employee (`Employee_Fuel_C`), including `OnNotEnoughFuelForTask` when the tank is empty.
- [ ] Are minigame records (`FuelStrike`, `NumberOfFuelRecords`) per player or per station save?

## Sources

- Trace: `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (lines ~646-1026 and the summary)
- Headers (`research/dumps/build-22000268/CXXHeaderDump/`):
  - `GSS2.hpp`: `AFuelStation`, `AFuelPistolBase`, `AFuelEnter`, `AFuelPriceBoard`, `AInteractableActor`, `AJerryCan`, `AGSSGameState`, `UInventoryComponent`, `UTrafficManagerSubsystem`, `UDA_FuelData`, `UPC_FuelOrder`, `UAddGasStationFuelGameAction`, `UGlobalEventSubsystem`, objectives, `FGameStateSave`
  - `GSS2_enums.hpp`: `EFuelMagazine`, `EFuelState`, `EEmployeeTask`, `EPriceBoardInteractionType`
  - BP headers: `FuelStation_Bp.hpp`, `FuelPistol.hpp`, `FuelEnter_00.hpp`, `FuelMiniGame.hpp`, `WBP_FuelBeforeTanking.hpp`, `WBP_FuelStatus.hpp`, `FuelPriceBoard_BP.hpp`, `FuelMagazine.hpp`, `FuelWheel.hpp`, `GoToFuelMagazine.hpp`, `TakeFuel.hpp`, `Employee_Fuel.hpp`
- Asset paths: `UE4SS_ObjectDump.txt`
