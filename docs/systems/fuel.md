# Fuel pumps

> **Status:** syncing (pump lock and client fills of host customers ship; payout formula, `ForceStopFuel`, tanker refill and price-change parameters are traced-pending).
> **Sources:** `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (9.68-11.6 s), `research/traces/2026-12-01_fuel-price-change_board.log`, `research/traces/2026-12-01_fuel-up-with-payment.log`, dump build `research/dumps/build-22000268-full` (headers, bytecode).
> **Needed by:** "Fuel tank levels and tanker refills", "Prices sync", "Host decides fill amount and price when a client fuels a host customer".

## Summary

Covers the pump nozzle (pick up / put down; who holds which pump), the fuelling minigame on a customer car (amount, payment), the station's fuel tank and how it is refilled (PC order, tanker), the fuel sell price, and the fuel employee.
In co-op every player sees the same pumps, tank and price. Two players must not hold the same nozzle. The tank, the price and the money a fill-up earns must be decided once, on the host.
A full fill-up with payment is traced. **The customer pays immediately, inside `AFuelStation:FinishFuelMiniGame`, into `GSSPlayerState:AddMoney`; there is no cash-desk step.** The whole minigame, including the tank drain, runs in the `FuelMiniGame_C` widget on the fuelling player's machine. **The station tank is the local player's `ItemInventory`** (the same component as the wallet and the warehouse, from bytecode), so like those it is per player until the mod shares it. Tank refills are mapped from bytecode only (`vehicles.md` has the tanker). Anything inferred from headers or call lists only is marked *(hypothesis)*.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AFuelStation` (`/Script/GSS2.FuelStation`) / `FuelStation_Bp_C` (`/Game/Blueprints/Buildings/FuelStation/FuelStation_Bp`) | native / BP | The pump. It owns the nozzle (`Pistolet` child actor), the fuelling speed, the jerry-can slot, the per-frame drain (`GetAndRemoveFuelFromInventoryInDeltaTime`) and the payout (`FinishFuelMiniGame`, which fires `OnExtraMoney`) |
| `AFuelPistolBase` / `FuelPistol_C` (`.../FuelStation/FuelPistol`) | native / BP | The nozzle. `PistolUse` / `PutDownPistol`, `PistolUser`, the car's fuel cap it is in. `StartMiniGame` / `StopMiniGame` are BP events called by the minigame widget |
| `AFuelEnter` / `FuelEnter_00_C` / `FuelEnter_<Car>_C` (`/Game/Blueprints/Vehicles/VehicleParts/FuelEnters/`) | native / BP | A car's fuel cap (a vehicle part, one BP per car model). Clicking it with the nozzle (`SimpleInteraction`, then `OpenFuelEnter`) creates the minigame. It holds `FuelMinigameWidgetClass` |
| `UFuelMinigameWidget` / `FuelMiniGame_C` (`/Game/Blueprints/Widgets/MiniGames/FuelMiniGame`) | native / BP | **The minigame and its driver.** `CurrentFuel` / `TargetFuel`. Its ubergraph (entered from `Tick`) is the only caller of the drain and of `ForceStopFuel`. `SPACE` / `StopTurbo` call `TurboSpeed(bool)`; `StopFuelingLPM` calls `StopFuel`, which calls `FinishFuelMiniGame`. Children: `FUEL_AIR_CLOCK_C` (gauge), `Fuel_Place_Holder_C`, `FuelMiniGame_Score_C` |
| `WBP_FuelBeforeTanking_C`, `WBP_FuelStatus_C`, `MiniGames_Tutorial_C` | BP widgets | The HUD shown while holding the nozzle, including the tank gauge (`Fuel_Slider`, `ALARM_ANIMATION(EFuelState)`). `CurInventory` is the local player character's `ItemInventory` (or `AirplaneItemInventory` at the airport) |
| `AAICharacterBase` / `AIHumanBase_BP_C` | native / BP | The customer. `OnFinishedTask(TaskClass, RenownReason, TaskResult, TotalMoney, Instigator)` then BP `Task Result` **pays the player** and updates stats and popularity (`customers.md`, `money.md`) |
| `AGSSPlayerState` / `GSSPlayerState_BP_C` | native / BP | **The wallet** (`ItemInventory.money`) and, by the same component, the station tank. `AddMoney`, `SubtractMoney`, `GetMoney`. Reached through `GSSFunctionLibrary:GetGSSPlayerState(WorldContext)` (local player) |
| `AGSSGameState` / `GSSGameState_BP_AiManger_C` | native / BP | Station-wide stats: `AddFuelMoney` (fuel profit), `UpdateHappyAngry` (popularity), minigame records; pending deliveries (`ProductsInventory`) |
| `AFuelPriceBoard` / `FuelPriceBoard_BP_C`, `FuelPriceBoard_big_BP_C` (`/Game/Blueprints/TrafficSystem/`) | native / BP | The price signs, plus the price-setting minigame (`InteractionType`: `FromWorld` / `FromPC`, set natively). It can open or close all stations |
| `WBP_FuelPriceBoardWidget_C` | BP widget | **Applies a price.** `ApplyPrice` and `ResetPrice` are the only BP callers of `TrafficManagerSubsystem:SetFuelSellPrice` and `FuelPriceBoard:OpenCloseAllFuelStations`. Both boards reach them from their popup events |
| `UTrafficManagerSubsystem` | native | **Holds the sell prices**: `FuelSellPrices`, `SetFuelSellPrice(FuelType, NewPrice, BroadcastUpdate, ActionInstigator)`, `OnFuelPriceUpdated`. The price feeds traffic (`GetCurrentFuelPriceTrafficImpact`). Saved in `FTrafficManagerData.FuelSellPrices` |
| `UDA_FuelData` (via `AGSSWorldSettings.VehiclesFuelData`) | data asset | Per fuel type: min, max and default sell price, and the buy-price curve |
| `UPC_FuelOrder` | native widget | The PC tab for ordering fuel (100 / 200 / 500 buttons, `TryOrderFuel`, `OrderFuel(Vehicle)`, `TargetInventory`, `OnFuelAdded`). No Blueprint subclass |
| `UAddGasStationFuelGameAction` | native GameAction | `FuelToAdd`. No Blueprint uses it; probably an upgrade or quest reward *(hypothesis)* |
| `FuelMagazine_C`, `FuelWheel_C` (`.../FuelStation/`), `GoToFuelMagazine_C` (`/Game/Blueprints/AI/Humans/Task/`) | BP | The station tank building, its valve wheel (`SimpleInteraction` sets `FuelMagazine_C.Open` unless a feature is owned), and the tanker driver's task that pours into the tank |
| `OilTruck_BP_C`, `Delivery_NBM_Gasoline_v3_C` | BP | The tanker and its driver (`vehicles.md`) |
| `UTakeFuel_C` (`/Game/Blueprints/AI/Humans/Task/TakeFuel`) | BP AI task | The customer's "wait at the pump" task, including the queue. Finished by `FinishFuelMiniGame`; `LeaveFuelStation` ends it (`customers.md`) |
| `UEmployee_Fuel_C` (`/Game/Blueprints/AI/Humans/Employees/Employee_Fuel`) | BP `UEmployeeTask` | The fuel attendant. Drains the tank itself (`RemoveFuelFromInventory`) and calls `FinishFuelMiniGame` with no widget (`workers.md`) |
| `AJerryCan` / `PickUpItem_JerryCan_C` | native / BP | A portable can. It is filled at the pump (`FuelStation_Bp_C.JerryCan`, `PutJerryCan`) |
| `UFuelCarsObjective`, `UReachFuelCapacityObjective`, `URefuelJerryCanObjective`, `UStatKeeper`, `QuestChallengeManager` | native | Quest objectives and stats. A fill calls `StatKeeper:AddValue` and `QuestChallengeManager:StatUpdated` |
| `UEconomyTracker` (`FuelManaged`, `FuelSold`, `FuelBought`) | native | Economy stats. Not called as a UFunction during a fill |
| Out of scope (DLC): `ABoatFuelDeliveryWheel`, `AFuelPistolMagazineBase.UsePistol`, `UWaterVehicleFuelMiniGame`, `UAirportFuelMinigameWidget`, the `AFuelStation` water and airport user setters | native | Boat and airport fuelling. Same pattern, handled later |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AFuelPistolBase.PistolUser` (BP also has `FuelPistol_C.User`) | `APawn*` | Who holds this pump's nozzle. The mod's pump lock reads it | `PistolUse` / `PutDownPistol` (also automatic at the end of a fill) |
| `FuelStation_Bp_C.PistolInUse` | bool | Meant as "nozzle out"; stays false while a player holds it (two-instance test), so unused | `OnPistolUserchanged(bool)` |
| `AFuelPistolBase.CurrentylUsedFuelEnter` (sic), `FuelPistol_C.Fuel Enter` | `AFuelEnter*` | Which car's fuel cap the nozzle is in | `PistolUse(Target, Instigator, FuelEnter)` from `OpenFuelEnter` *(hypothesis)* |
| `AInteractableActor.GetCurrentUser()` / `GetCurrentEmployee()` | getter | The customer at the head of the pump's queue, and the employee working it. Not the nozzle holder | queue changes (`AddToQueue`, `QuitQueue`) |
| `AFuelStation.FuelType` | `EFuelMagazine` (`GAS_STATION`, `AIRPORT`) | Which tank this pump draws from | placement |
| `AFuelStation.CurrentFuelSpeed`, `bIsHoldingSpace`, `SuccessTolerance` | float, bool, float | Flow rate (`CalcFuelSpeed`), space-held boost, how close counts as a hit | during the minigame |
| `AFuelStation.CurrentMoney` | float | No Blueprint touches it; perhaps the price of the current fill, computed natively *(hypothesis)* | ? |
| `FuelMiniGame_C.CurrentFuel`, `TargetFuel`, `FuelMultiply`, `IsFueling`, `FinishedMinigame`, `TimeSinceStart`, `AICharacter`, `FuelStation`, `FuelPistol` | float, bool, refs | Pumped so far, the customer's target (`AICharacterBase.FuelAmount`), turbo multiplier, minigame state, actors. **Local widget state on the fuelling machine only** | per tick while fuelling |
| `AAICharacterBase.FuelAmount` | float | Fuel the customer wants; the minigame reads it for `TargetFuel` | customer spawn (host RNG); sent in `CustomerTask.fuel` |
| `AGSSPlayerState.ItemInventory` (0x320) `.CurrentFuelCapacity` / `MaxFuelCapacity` / `FuelState` | float, float, `EFuelState` (`IsOk`, `NoOk`, `NoFuel`) | **Station tank level.** Per player. Fuel BPs reach it as the local player character's `GSSCharacterBase.ItemInventory` and the employee also as `GSSPlayerState.ItemInventory`, so both point at one component *(hypothesis, strongly supported)* | `AddFuel` (pour, employee), `GetAndRemoveFuelFromInventoryInDeltaTime` (player fill) |
| `AGSSPlayerState.ItemInventory.money` | float | **The wallet.** A fill pays here | `AddMoney` in `AIHumanBase_BP_C:Task Result` |
| `AGSSGameState.FuelEarnedMoney`, `FuelSpendMoney` (`AddFuelMoney`) | float | Fuel profit and loss stats | `AddFuelMoney` in `Task Result`; order |
| `AGSSGameState` popularity (happy/angry) | ? | Station renown | `UpdateHappyAngry(Count, Instigator, SourceOfRenown, HappyReason)` in `Task Result` |
| `AGSSGameState.ProductsInventory.CurrentFuelCapacity`, `AirportFuel`; save `FuelToDelivery` / `AirportFuelToDelivery` | float | Fuel ordered, not yet poured *(hypothesis: `SetupDeliveryCars` and `OilTruck_BP_C` read these and move them into the tanker)* | `PC_FuelOrder:TryOrderFuel`, tanker spawn |
| `AGSSWheeledVehicle.ItemInventory.CurrentFuelCapacity` on `OilTruck_BP_C` | float | Fuel in the tanker | `SetupDeliveryCars`, pouring |
| `FuelMagazine_C.Open` | bool | Valve open; pouring waits for it unless a feature is owned *(hypothesis)* | `FuelWheel_C:SimpleInteraction` |
| `UTrafficManagerSubsystem.FuelSellPrices` | `TArray<FFuelSellPriceData{FuelType, FuelSellPrice}>` | **Price per unit** charged to customers | `SetFuelSellPrice` |
| `AFuelPriceBoard.CurrentDisplayPrice`, save `FuelBoardDisplayPrice` | float | The price shown on the sign | price change |
| `UPC_FuelOrder.AmountToOrder`, `TodayCost`, `MagazineType` | float, float, enum | The order being prepared in the PC UI | UI clicks (local) |
| `AGSSGameState.FuelStrike`, `FuelLast`, `NumberOfFuelRecords`, `MinFuelRecordVal`, `FuelingTuTDone` | int, float, bool | Minigame streak and records, tutorial flag. Read by the fuel widgets | end of minigame *(hypothesis: native)* |
| `AGSSGameState.JerryCanFuel`, `AJerryCan.MaxFuel` | float | Jerry-can contents | `SetFuel`, `USetJerryCanFuelGameAction` |
| `UEmployee_Fuel_C.FuelStation`, `Customer`, `CurrentlyFueling`, `bCarFueled` | refs, bool | The employee's current pump and car | employee task tick |

## Flow

### Nozzle pick-up and put-down

Trace `trash-pickup-throw_fuel-pump.log`. The car at the pump is an `AmericanPickup_BP_C` whose customer runs `TakeFuel_C`.

1. (from 9.684 s, per frame, muted at >15/s) `FuelStation_Bp_C:CanBeInteractable` (S) calls `InteractableActor:GetCurrentEmployee` (N); then `FuelStation_Bp_C:GetInteractionName` (S). The look-at prompt, local.
2. (10.834) `PlayerCharacter_BP_C:Action_LPM_Pressed`, `ForceTraceLine`, then `FuelStation_Bp_C:SimpleInteraction` (S), which calls `Item:SimpleInteraction` (N) and `InteractableActor:GetCurrentUser` x2 (N). The click only proceeds when the current user (the queue head customer) has a `Vehicle` with a fuel cap (bytecode, `FuelClient`).
3. Then `FuelPistol_C:PistolUse` (S), which leads to:
   - `GSSCharacterBase:SetHandleActor` (N), `GSS_PlayerOverlay:UpdateHandleActor`, `GSS_InteractionManager:OnHandleActorUpdated`. The nozzle becomes the held "handle actor" (`interaction.md`).
   - `FuelStation_Bp_C:OnPistolUserchanged`, then `PistolUserChanged` (S).
   - HUD: `WBP_KeyBindedAction`, `WBP_PressInTutorial`, `WBP_PressForTutorial`, `MiniGames_Tutorial_C:Construct` (+ `GSS_NewHud:AddToOtherWidgets`), `WBP_FuelStatus_C:Construct`, `WBP_FuelBeforeTanking_C:Construct`, then `MinigameTutorialWidget:FillTutorialInfo`, `UpdateOnGamePad`, `UpdateOnFuelStatus`, `ActionManagerSubsystem:GetUnlockableUIState`.
   - `TaskBase:StartAssistant` (N) on the customer's `TakeFuel_C`. The waiting customer learns that a player is serving them.
4. (10.834-11.5, every tick, muted at 10.917) `InteractableActor:GetCurrentUser` x2, `FuelEnter:GetVehicleInventory` (N), `FuelEnter_00_C:ShowFuelEnter` (S), `FuelStation_Bp_C:IsNotInStationRange` (S). Hose-range check; highlights the car's fuel cap. Probably from `FuelStation_Bp_C:ReceiveTick` (its ubergraph calls `ShowFuelEnter` and `IsNotInStationRange`).
5. (10.951) `Action_LPM_Released`. Nothing fuel-related.
6. (11.501) `Action_LPM_Pressed`, `FuelStation_Bp_C:SimpleInteraction`, `FuelPistol_C:PistolUse`, `FuelPistol_C:PutDownPistol`, `SetHandleActor` (empty), `OnPistolUserchanged`, `PistolUserChanged`. The HUD is torn down (`WBP_FuelBeforeTanking_C:Destruct`, `MiniGames_Tutorial_C:Destruct`, `GSS_NewHud:RemoveFromOtherWidgets`) and `TaskBase:StopAssistant` runs on `TakeFuel_C`.

### Full fill-up with payment

From `fuel-up-with-payment.log` (level-2 save). `Customer_NBM_FE_14_C` (task `TakeFuel_C_2147477316`) waits at `FuelStation_Bp_2` with a `NewCar_04_BP_C`. A second customer waits in the queue and polls `TakeFuel_C:CheckIfCanMoveLine` once a second.

1. (0.867) Nozzle pick-up as above. The hose-range tick is muted at 0.917.
2. (2.450) Click on the fuel cap: `Action_LPM_Pressed`, `ForceTraceLine`, `Product:GetAllowInteraction` (N), `FuelEnter_00_C:SimpleInteraction` (S), `VehiclePart:GetOwnerVehicle` (N), `AICharacterBase:GetAICharacterState` (N; must return `Wait`, 0), then `FuelEnter_00_C:OpenFuelEnter` (S). Inside `OpenFuelEnter`:
   - The minigame widgets are created: `FuelMiniGame_Score_C`, `FUEL_AIR_CLOCK_C`, `WBP_FuelStatus_C`, `Fuel_Place_Holder_C`, then `FuelMiniGame_C:Construct`, which calls **`FuelPistol_C:StartMiniGame` (S)** and `GSSPlayerCharacter:SetCharacterState` (N), then `FUEL_AIR_CLOCK_C:Set_Goal_Value` (the target mark).
   - `FuelPistol_C:PistolUse` (S, aimed at the fuel cap), `AddPistolOffsetWhenConnected`, `GSSCharacterBase:SetHandleActor` (N). The nozzle leaves the hand and sits in the car. The pre-tank HUD is destroyed.
   - `FuelEnter_00_C:DisableInteractionInfo`.
   - No `AFuelStation` or customer function runs at the start; it exists only on the fuelling machine.
3. (from 2.450, every frame, muted at 2.500) The drain: `FuelStation:GetAndRemoveFuelFromInventoryInDeltaTime` (N, on `FuelStation_Bp_2`), then `FuelMiniGame_C:OnFuelUpdate(CurrentFuelAmount)`, `Fuel_Place_Holder_C:OnFuelChanged`, `Fuel_Place_Holder_C:UpdateFuelMinigame`, `FUEL_AIR_CLOCK_C:SetPointer`.
   - The only caller is the `FuelMiniGame_C` ubergraph, entered from `FuelMiniGame_C:Tick` (bytecode). **The tank drain is driven by a UI widget's tick on the fuelling player's machine.**
   - `FuelMiniGame_C` and `Fuel_Place_Holder_C` bind `InventoryComponent.OnFuelUpdated` on the local player character's `ItemInventory`, so the drain lowers the station tank and their gauges follow it.
4. (3.667-5.517) Turbo, four bursts: `FuelMiniGame_C:SPACE`, `TurboSpeed(true)`, `FUEL_AIR_CLOCK_C:StartEffectUI`; release `StopTurbo`, `TurboSpeed(false)`, `EffectToNormal`. All widget BP; the widget sets `FuelStation.bIsHoldingSpace`, which the native drain reads *(hypothesis)*.
   - `FuelMiniGame_C:CustomEvent_1` fires at 4.700, then every frame from 4.917. It is the widget's own timer (`K2_SetTimerDelegate`, `FuelMiniGame_C.Timer`) and calls nothing native.
5. (6.901, one frame) **Finish and payment.** `FuelMiniGame_C:StopFuelingLPM` (S), `StopFuel` (S), **`FuelStation:FinishFuelMiniGame(SpentFuel, TargetFuel)` (N)**, which calls:
   - `FuelStation_Bp_C:OnExtraMoney(ExtraMoney)` (S, BP event fired from native), `MAIN_NOTIFICATION_C:Construct`. The BP only shows the amount; it calls no money function, so the bonus is presumably inside `TotalMoney` *(hypothesis)*.
   - `QuestChallengeManager:StatUpdated` (N).
   - **`AIHumanBase_BP_C:OnFinishedTask(TaskClass, RenownReason, TaskResult, TotalMoney, Instigator)` (S, on the customer), then `Task Result` (S)**, which pays out:
     - `GSSFunctionLibrary:GetGSSPlayerState`, **`GSSPlayerState:AddMoney` (N)**, `Money_Widget_WBP_C:MoneyUpdate`, `QuestChallengeManager:StatUpdated`.
     - `VIPSubsystem:GetCurrentMapDLC` / `IsVIPBonusActive` (x2), `NPC_MONEY_WIDGET_C` (the floating "+$").
     - **`GSSGameState:AddFuelMoney` (N)**, `GSSFunctionLibrary:GetStatKeeper`, `StatKeeper:AddValue` (N).
     - **`GSSGameState:UpdateHappyAngry` (N)**, `Happy_Widget_C`, `TestScalingWidget_C:UpdateHappy` x3.
   - `TakeFuel_C:FinishBeginTask` (S), `TaskBase:FinishBeginTask` (N), `ClearQueueTimer`, `RemoveNotification`, then the thank-you dialog (`WBP_3D_Dialog_C:PlayDialogue`) and happy animation.
6. (6.901, same frame, still inside `StopFuel`)
   - `FuelMiniGame_C:FuelFinished_AchievementEvent(TargetDifference)`, `AchievementManager:NativeHandleAchievement` x2.
   - `FuelPistol_C:StopMiniGame` (S), `SetCharacterState`, `FuelPistol_C:PistolUse`, **`PutDownPistol`**, `SetHandleActor`, `OnPistolUserchanged`, `PistolUserChanged`; `TaskBase:StopAssistant` on `TakeFuel_C`. **The nozzle returns to the pump by itself.**
   - `FuelMiniGame_C:Destruct` and the other widgets; `GSS_PlayerOverlay:ShowTabHolder`; `FuelEnter_00_C:OpenFuelEnter` again (closes the cap *(hypothesis)*).
7. **No cash desk.** Payment is complete at 6.901. In the remaining 14 s there is no register call and no `AddCashMoney`.
8. (7.117) The customer leaves the pump: `NPC_NBM_Female_AnimBp_C:EndHappyActionAnim`, `TakeFuel_C:LeaveFuelStation` (S), `TaskBase:FinishEndTask` (N). Inside that call the queued customer's `TakeFuel_C:StartTask`, `InQueueOrCanBeAdded`, `InteractableActor:AddToQueue` (N), `UpdateCarPath`, `MoveInQueue` move the line up, and the served customer gets `GoToHome_C:InitializeTask` / `StartTask`. (7.350) `AIHumanBase_BP_C:RotateToTarget`, `BTT_MoveToVehicle_C:OnSuccess_9A0F57544FBE668D7C11DFAFDFA21B3E`: she walks back to her car.
9. (8.900) `FuelPistol_C:LimpEvent` (the hose's `LimpTimerHandle`).
10. The trace ends at 20.7 s before the served customer despawns. The departure and the despawn at `ExitPoint_BP_C` are covered by `customers.md` and `vehicles.md`.

Noise: `BackMask:AwardMoney` and `InventoryComponent:AddMoneyInventory` (5.567, 11.234) are trunk loot for new cars, not payment.

### Changing the fuel price (board, world mode)

From `fuel-price-change_board.log`. A player edits the price on `FuelPriceBoard_BP_2` and accepts the popup. A customer was queued at `FuelStation_Bp_2`.

1. (0.967) `Action_LPM_Pressed`, `FuelPriceBoard_BP_C:CanBeInteractable`, `FuelPriceBoard:IsInteractable` (N), `FuelPriceBoard_BP_C:SimpleInteraction`, `Item:SimpleInteraction`. Then `OnSetMinigameActive`, `SetCloseStationVisiblity`, `K2_OnEndViewTarget` (camera to the board), reads of `DA_FuelData:GetDefaultFuelPrice` / `GSSGameState:GetFuelSellPrice`.
2. (2.417) Editing the digits reads `DA_FuelData:GetMinFuelPrice` / `GetMaxFuelPrice` (clamping). **Nothing is applied while editing.**
3. (3.717) `FuelPriceBoard_BP_C:ShowConfirmationPopup` (S), `TrafficManagerSubsystem:GetFuelSellPrice`.
4. (4.750) Accept: `FuelPriceBoard_BP_C:OnPopupExitEvent(bAccepted)` (S) calls `WBP_FuelPriceBoardWidget_C:ApplyPrice` (bytecode; muted in the trace), which in one frame calls:
   - `FuelPriceBoard:OpenCloseAllFuelStations` (N) twice (close, then open *(hypothesis)*). Closing **sends every customer queued for fuel home**: `AIHumanBase_BP_C:GoToHome`, `AICharacterBase:GoToHome`, `TakeFuel_C:FinishBeginTask` / `ClearQueueTimer` / `RemoveNotification` / `QuitQueue`, then `GoToHome_C:InitializeTask` / `StartTask`. `ApplyPrice` has no comparison, so this happens on every accepted change, up or down.
   - `TrafficManagerSubsystem:SetFuelSellPrice(FuelType, NewPrice, BroadcastUpdate, ActionInstigator)` (N). It clamps against `DA_FuelData`, then calls `AISpawnPoint:OnTrafficImpactUpdated(int)` on every spawn point. **The price takes effect immediately** and changes customer spawn timing right away.
   - `FuelPriceBoard:OnPopupExit(bAccepted, bCloseMinigame)` (N).
5. (6.467) Leaving the board: `FuelPriceBoard:CancelMinigame`, `K2_OnBecomeViewTarget`, `OnSetMinigameActive`, `SetCloseStationVisiblity`, `FuelPriceBoard:SetupInteractionType`.

The reset button takes the same shape: `FuelPriceBoard_BP_C:OnPopupResetDefaultExitEvent` calls `WBP_FuelPriceBoardWidget_C:ResetPrice` (default price, `OpenCloseAllFuelStations`, `SetFuelSellPrice`). The PC mode is the same board actor with `InteractionType` `FromPC`, set natively (no Blueprint calls `SetInteractionType`), so it goes through the same popup events *(hypothesis)*.

### Tank refill (bytecode only)

See `vehicles.md` for the truck. Fuel side:

1. `PC_FuelOrder:TryOrderFuel` (N, native widget). Pays and records the pending fuel natively *(hypothesis, like `PC_OrderList:TryOrderProducts`)*; `UGlobalEventSubsystem.OnFuelOrdered(Destination, FuelAmount)` fires.
2. `AIManager_BP_C:SetupDeliveryCars`, fuel branch: `InventoryComponent:AddFuel` on the tanker's `ItemInventory`, the amount read from `GSSGameState.ProductsInventory.CurrentFuelCapacity` / `AirportFuel` times a factor *(hypothesis)*. The driver gets `GoToFuelMagazine_C`.
3. `FuelWheel_C:SimpleInteraction` (player): checks the driver's state and `GSSGameState:CheckIfFeatureOwned`, then sets `FuelMagazine_C.Open` and turns the wheel.
4. `GoToFuelMagazine_C:TickObject`: once the valve is open (or `IsPlayerInteractionNeeded` is false), `UsePistol` on the tanker's nozzle and, per tick, `InventoryComponent:AddFuel` from the truck's `ItemInventory` into `GSSCharacterBase.ItemInventory` (the station tank) by `AmountOfFuelPerTick` until `MaxFuelCapacity`. `OilTruck_BP_C:SpawnPouringSound` / `FadePouringSound`. Then `FinishBeginTask` / `FinishEndTask` and the truck leaves.

## Hook points

Natives called from Blueprint bytecode can't be skipped (ADR 0002); the table blocks their Blueprint callers instead.

| Function | Pre/Post | Use |
|---|---|---|
| `FuelStation_Bp_C:SimpleInteraction` (S) | pre | **Shipped:** skipped for anyone else while the pump is held (`StationLocks`) |
| `FuelPistol_C:PistolUse` / `PutDownPistol` (S) | post | Lock claim and release, read through `AFuelPistolBase.PistolUser` (shipped as a poll). `PistolUse` also runs inside `OpenFuelEnter` and `StopMiniGame` |
| `FuelStation_Bp_C:OnPistolUserchanged` (S) | post | Nozzle visuals for remote holders (attach the nozzle to the puppet) |
| `AICharacterBase:GetAICharacterState` (N) | post | **Shipped (client):** returns `Wait` for staged replicas so the fuel cap opens the minigame |
| `FuelEnter_00_C:SimpleInteraction` (S) | pre | Start of a fill. Shipped: logged on both sides |
| `FuelPistol_C:StartMiniGame` / `StopMiniGame` (S) | post | Mark a pump "fuelling car X" / free. Called from `FuelMiniGame_C:Construct` / `StopFuel` |
| `AFuelStation:GetAndRemoveFuelFromInventoryInDeltaTime` (N) | none | Runs every frame from widget bytecode, so it can't be blocked. Tank authority goes through the tank level instead (see the authority plan) |
| `FuelMiniGame_C:StopFuel` (S) | pre | Single exit of a player fill. Read `CurrentFuel` / `TargetFuel` here for the host |
| `AFuelStation:FinishFuelMiniGame` (N) | none | Called from widget and employee bytecode, so not blockable |
| `AIHumanBase_BP_C:Task Result` (S) | pre | **Shipped (client):** blocked for replicas; its `TaskResult` and `money` go to the host as `CheckoutResult` (`RemoteCheckout`, `FuelClient`) |
| `AIHumanBase_BP_C:OnFinishedTask` (S) | call | **Shipped (host):** called with `FUEL_CUSTOMER_SERVED` and the client's result, then `TakeFuel_C` `FinishBeginTask` (`CheckoutHost`) |
| `AGSSPlayerState:AddMoney` / `SubtractMoney` (N) | poll | Wallet; shipped as a poll in `MoneyShare` |
| `AGSSGameState:AddFuelMoney`, `UpdateHappyAngry` (N) | post | **Host:** stats and popularity, sent with the popularity sync |
| `UInventoryComponent.CurrentFuelCapacity` on the player's `ItemInventory` | poll | Tank level detector on both sides (twice a second, like `WarehouseShare`) |
| `WBP_FuelPriceBoardWidget_C:ApplyPrice` / `ResetPrice` (S) | pre | **Client:** block and send `FuelPriceRequest` (new price, or default). Blocking here also stops the client's own `OpenCloseAllFuelStations` sending replica customers home. Covers both boards and the PC mode |
| `UTrafficManagerSubsystem:SetFuelSellPrice` (N) | post | **Host:** broadcast `FuelPrice`. Clients apply it by calling `SetFuelSellPrice` (only the subsystem and spawn timers react; spawn timers are inert on clients) |
| `PC_FuelOrder:TryOrderFuel` (N) | pre | Top-level native from a button, so blockable. **Client:** forward to the host (call forwarding) once the host can place a fuel order; until then let it run locally |
| `FuelWheel_C:SimpleInteraction` (S) | pre | **Client:** forward to the host once the tanker replicates (the host's driver waits on the host's valve) |
| `GoToFuelMagazine_C:StartTask` / `FinishBeginTask`, `OilTruck_BP_C:SpawnPouringSound` / `FadePouringSound` | post (host) | Pour start and end, for `TankerPour` |
| `UEmployee_Fuel_C:TickObject` | skip (client) | Employees run on the host only (`workers.md`) |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Pump lock (who holds which nozzle) | **host-arbitrated**, first claim wins. Shipped (`StationLocks`, protocol 6) | Pick-up skipped while another player holds it |
| Nozzle visuals for remote users | owner's input, relayed by the host | Attach the nozzle and cable to the puppet; no gameplay |
| Minigame input (click, turbo, stop) | **client that holds the nozzle**; the whole minigame lives in its `FuelMiniGame_C` | Run it locally |
| Which host customer a client may fuel | **host** (`CustomerTask` with `TakeFuel_C` at that pump, nobody assisting). Shipped (`FuelClient`, `CheckoutHost`) | Stage the replica at the pump; report the result |
| Fill amount and money earned | **host**. Shipped: the host pays what the client's `Task Result` reports (`CheckoutResult.money`), within sanity limits. Next: send `SpentFuel` too and have the host compute the money from its own price (blocked on the payout trace) | Report `CheckoutResult` (+ spent fuel) |
| Player money (wallet) | **host-owned, one shared wallet**. Shipped (`MoneyShare`) | Apply host totals |
| Fuel stats and popularity (`AddFuelMoney`, `UpdateHappyAngry`, `StatKeeper`) | **host** (side effects of `Task Result`, which runs only there) | Display only |
| Station tank level (`CurrentFuelCapacity` on the player's `ItemInventory`) | **host-owned**. Every side polls it; clients send changes as deltas (their own fills, a tanker they ordered), the host applies them with `AddFuel` and broadcasts the level, like `WarehouseShare`. A field mirror (`ADDING.md`) fits once it takes deltas | Report deltas; set the field to the host's level |
| Customer finishing `TakeFuel`, leaving, the queue moving up | **host** | Replicated AI (`customers.md`) |
| Fuel sell price | **host-owned** (any player may request it) | Block `ApplyPrice` / `ResetPrice`, send `FuelPriceRequest`; apply `FuelPrice` with `SetFuelSellPrice`. Editing the digits is local UI |
| Queued fuel customers leaving on a price change | **host** (side effect of `OpenCloseAllFuelStations`) | Nothing; the customers leave via replicated AI |
| Buy price / daily curve (`GetFuelBuyPrice(Type, DayOffset)`) | deterministic from the synced day | Read-only |
| Fuel order | today: the ordering machine (native widget, like product orders). Target: **host** via call forwarding of `TryOrderFuel` | Until then the client's own tanker pours into its own tank, and the tank delta reaches the host |
| Tanker spawn, route, pour | **host** (spawn sync of `OilTruck_BP_C` and driver, `vehicles.md`) | Replica truck; valve click forwarded to the host |
| Customer target amount (`FuelAmount`) | **host** (spawn RNG). Shipped in `CustomerTask.fuel` (protocol 22) | Copied onto the replica |
| Fuel employee | **host** | Pump AI suppressed; see the pump via lock state (employee as user) |
| Achievements (`FuelFinished_AchievementEvent`) | the fuelling player's machine | Local, not synced |

## Sync design (draft)

### Implemented: pump lock (protocol 6, `game/shop/StationLocks`)

- Each side watches its registered pumps through the nozzle: `AFuelStation.Pistolet` (child actor component), its `ChildActor` (the `FuelPistol_C`), then `AFuelPistolBase.PistolUser`. Taking the nozzle claims the pump on the host (`LockClaim`); putting it back releases it.
- The host keeps the lock table (first claim wins) and broadcasts `LockState`. Tested with two instances.
- `FuelStation_Bp_C:SimpleInteraction` is skipped (ADR 0002) for anyone else while the pump is held. The skip is logged once; there is no in-game message.

### Implemented: clients fuel host customers (protocols 21-22, `game/shop/checkout/FuelClient`, `CheckoutHost`)

- Without a customer in the pump's queue the nozzle can't be picked up, because `SimpleInteraction` needs `GetCurrentUser`. Every 0.5 s the client takes the first host customer whose `TakeFuel_C` task aims at the pump, gives its replica a `TakeFuel_C` task, calls `AddToQueue`, points the replica's `AICharacterBase.Vehicle` at its replica car and makes the replica own that car (`SetOwner`).
- The pump's click casts the current user's `Vehicle`, then a child actor component's `ChildActor`, to `FuelEnter`. The game drops the fuel cap from a car whose `AGSSWheeledVehicle.VehicleOptymalizeType` isn't fuel, so the host sends the car's setup in `CustomerSpawn` (protocol 21) and the client sets it before `FinishSpawningActor`. Staging also calls `VehicleInteractMode(true)`.
- `FuelEnter_00_C:SimpleInteraction` only opens the minigame when the owner's state is `EAIState::Wait` (0). A replica reads 2, so the client returns 0 for staged replicas. The target comes from `FuelAmount`, sent in `CustomerTask` (protocol 22). The replica is kept at the head of the queue until the fill is reported.
- The replica's `TakeFuel_C` queue, movement and notification functions are blocked. `FinishFuelMiniGame` calls `OnFinishedTask` on the replica, whose `Task Result` is blocked and sent as `CheckoutResult`. The host checks the customer still has `TakeFuel_C` at that pump with nobody serving it, then calls `OnFinishedTask` with `FUEL_CUSTOMER_SERVED` and `FinishBeginTask`.
- **Not yet:** the money comes from the client's pump and fuel price, the client's own tank drains, and the host's tank doesn't.

Pump ids: level pumps live in `Logic_Main` and keep their object path on every machine (`FuelStation_Bp_2`; `world.md`), and `EntityRegistry` registers them by class. Pumps from upgrade sublevels are an open question in `building.md`.

### Next messages

| Message | Dir | Channel | Fields |
|---|---|---|---|
| CheckoutResult (existing, extended) | C to H | reliable | add `f32 spentFuel`, `f32 targetFuel` for pumps, so the host can price the fill itself |
| TankLevel | H to all | reliable, on change, at most 2 Hz | `u8 fuelType`, `f32 current`, `f32 max`, `u8 fuelState` |
| TankDelta | C to H | reliable | `u8 fuelType`, `f32 delta` (finite, non-zero) |
| FuelPriceRequest | C to H | reliable | `u8 fuelType`, `u8 reset`, `f32 newPrice` |
| FuelPrice | H to all | reliable | `u8 fuelType`, `f32 sellPrice`, `f32 boardDisplayPrice` |
| TankerPour | H to all | reliable | see `vehicles.md` |
| JerryCanFuel | H to all | reliable | `u32 itemId`, `f32 fuel` |

Join-in-progress needs both `TankLevel`s and `FuelPrice` (the pump locks already come with `LockState`).

## Open questions / next traces

- [x] **Trace: a full fill-up with payment.** Done (`fuel-up-with-payment.log`).
- [x] Is payment immediate at `FinishFuelMiniGame`, or at the cash desk? **Immediate**, same frame, through `Task Result`. No register step.
- [x] Can the host finish a remote player's fill with no widget or nozzle in the car? Shipped without it: `CheckoutHost` calls `OnFinishedTask` and `TakeFuel_C` `FinishBeginTask` directly. `Employee_Fuel_C` also calls `FinishFuelMiniGame` with no widget (bytecode).
- [x] Does `GetGSSPlayerState(WorldContext)` always return the local state, and where is the wallet? `AGSSPlayerState.ItemInventory.money` (`money.md`); one shared wallet ships (`MoneyShare`), and a client's fill is paid on the host.
- [x] Which inventory does the drain change? The station tank: `FuelMiniGame_C` and `Fuel_Place_Holder_C` bind `OnFuelUpdated` on the local player character's `ItemInventory` (bytecode).
- [x] Is the drain caller `FuelMiniGame_C:Tick`? Yes: only the `FuelMiniGame_C` ubergraph calls `GetAndRemoveFuelFromInventoryInDeltaTime`, entered from `Tick` (bytecode).
- [x] What are `OnExtraMoney` and `FuelMiniGame_C:CustomEvent_1`? `OnExtraMoney` is fired natively by `FinishFuelMiniGame`; the BP only shows a notification. `CustomEvent_1` is the widget's own timer, local.
- [x] **Trace: the served customer leaving.** Covered by the shipped customer sync (`CustomerTask`, `AiTransforms`, `CustomerGone`); the despawn at `ExitPoint_BP_C` is mapped in `vehicles.md`.
- [x] **Trace: changing the price (world mode).** Done; see Flow.
- [x] Price change from the PC (`FromPC`)? Same board actor and popup events: `ApplyPrice` / `ResetPrice` are only reached from `FuelPriceBoard_BP_C` and `FuelPriceBoard_big_BP_C` (bytecode). Blocking those two covers both modes *(hypothesis until traced)*.
- [x] Does a price change send queued customers home even when the price went down? Yes: `ApplyPrice` calls `OpenCloseAllFuelStations` with no comparison (bytecode). Intended or not, co-op only has to keep it on the host.
- [x] Which `UInventoryComponent` is the station tank? The local player's `ItemInventory`, the wallet and warehouse component (`Employee_Fuel_C` reads it as `GSSPlayerState.ItemInventory` and drains it as `GSSCharacterBase.ItemInventory`; `WBP_FuelBeforeTanking_C.CurInventory` is the player character's). So it is per player.
- [x] Does `GetCurrentUser` read `PistolUser`? No. It returns the customer at the head of the pump's queue (`FuelClient` relies on that); the lock reads `PistolUser` itself.
- [x] Is `FuelStation_Bp_N` naming stable across machines? Yes for level pumps (`Logic_Main`, entity registry test). Built pumps: `building.md`.
- [ ] **Trace: payout and fill end** (blocks "Host decides fill amount and price when a client fuels a host customer"). With GSSTracer parameter logging, fuel one customer three times: stop short of the target, stop on it, overfill with turbo. Also walk away mid-fill once. Watch `FuelStation:FinishFuelMiniGame` (`SpentFuel`, `TargetFuel`), `FuelStation_Bp_C:OnExtraMoney`, `AIHumanBase_BP_C:OnFinishedTask` (`TotalMoney`, `TaskResult`, `RenownReason`), `GSSPlayerState:AddMoney`, `FuelMiniGame_C:ForceStopFuel`, `FuelMiniGame_C:StopFuel`, `TrafficManagerSubsystem:GetFuelSellPrice`. Answers: money as a function of spent fuel and price, what counts as a failed fill, and whether `ForceStopFuel` reaches `FinishFuelMiniGame`.
- [ ] **Trace: fuel order and tanker** (blocks "Fuel tank levels and tanker refills"). As in `vehicles.md`: order 100 fuel on the PC Fuel tab, walk to the fuel magazine, turn the wheel if asked, wait until the tanker leaves. Watch `PC_FuelOrder:TryOrderFuel`, `PC_FuelOrder:OrderFuel`, `PC_FuelOrder:OnFuelAdded`, `AIManager:SetupDeliveryCars`, `InventoryComponent:AddFuel`, `FuelWheel_C:SimpleInteraction`, `GoToFuelMagazine_C:StartTask` / `FinishBeginTask`, `OilTruck_BP_C:SpawnPouringSound`. Probe `GSSPlayerState.ItemInventory.CurrentFuelCapacity` and `GSSGameState.ProductsInventory.CurrentFuelCapacity` before the order, after it and after the pour.
- [ ] **Trace: price parameters** (blocks "Prices sync"). With parameter logging, accept a new price on the board and press reset once. Watch `WBP_FuelPriceBoardWidget_C:ApplyPrice`, `WBP_FuelPriceBoardWidget_C:ResetPrice`, `TrafficManagerSubsystem:SetFuelSellPrice` (`BroadcastUpdate`, `ActionInstigator`), `FuelPriceBoard:OpenCloseAllFuelStations` (`bOpen` order). Then repeat from the PC to confirm the `FromPC` path.

### Deferred

- `UEconomyTracker:FuelSold` inside `AddMoney`: economy stats, host-only either way.
- Jerry-can fills (`PutJerryCan`, `JerryCan:SetFuel`): not on the roadmap yet. The fuel employee trace lives in `workers.md`.
- Minigame records (`FuelStrike`, `NumberOfFuelRecords`): station stats on the game state; the host's values are what the save keeps.

## Sources

- Traces: `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (lines ~646-1026), `2026-12-01_fuel-price-change_board.log` (0.97-6.5 s), `2026-12-01_fuel-up-with-payment.log` (0.87-20.7 s; payout at 6.901), `2026-12-01_register-checkout.log` (summary)
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`): `GSS2.hpp` (`AFuelStation`, `AFuelPistolBase`, `AFuelEnter`, `AFuelPriceBoard`, `AInteractableActor`, `AJerryCan`, `AGSSGameState`, `AGSSPlayerState`, `AGSSCharacterBase`, `AAICharacterBase`, `UInventoryComponent`, `UTrafficManagerSubsystem`, `FTrafficManagerData`, `UDA_FuelData`, `UPC_FuelOrder`, `UAddGasStationFuelGameAction`, `UGlobalEventSubsystem`, `UEconomyTracker`, `FGameStateSave`), `GSS2_enums.hpp` (`EFuelMagazine`, `EFuelState`, `EPriceBoardInteractionType`, `ETaskResult`, `ERenown_Reasons`)
- Bytecode (`research/dumps/build-22000268-full/bytecode/`): `FuelMiniGame_C`, `Fuel_Place_Holder_C`, `FuelStation_Bp_C`, `FuelPistol_C`, `WBP_FuelBeforeTanking_C`, `WBP_FuelPriceBoardWidget_C`, `FuelPriceBoard_BP_C`, `FuelPriceBoard_big_BP_C`, `Employee_Fuel_C`, `FuelWheel_C`, `FuelMagazine_C`, `GoToFuelMagazine_C`, `OilTruck_BP_C`, `AIManager_BP_C`
- Mod: `mod/GSSCoop/src/game/shop/StationLocks.cpp`, `game/shop/checkout/FuelClient.cpp`, `game/shop/checkout/CheckoutHost.cpp`, `game/shop/checkout/RemoteCheckout.cpp`
