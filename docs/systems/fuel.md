# Fuel pumps

> **Status:** syncing (pump lock, nozzle visuals and client fills of host customers ship; the sell price follows the host: clients repeat the host's `SetFuelSellPrice` and copy `FuelSellPrices` every second; a client's price change is made by the host's board (protocol 30), and every machine redraws its signs from the price in use; the gas station tank is host-owned and shared (fills, tanker pours, a client's valve turn made on the host's wheel; the host's tanker hose, pour sound, delivery notification and valve marker show on clients); a client's gas station fuel order moves to the host's pending fuel, poured into the tank after 90 s if no tanker takes it; a client's fill is paid on the host, capped by the host's price; the payout formula itself, `ForceStopFuel` and the airport tank are still open).
> **Sources:** `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (9.68-11.6 s), `research/traces/2026-12-01_fuel-price-change_board.log`, `research/traces/2026-12-01_fuel-up-with-payment.log`, `research/traces/2026-12-02_fuel-order-tanker-pour.log`, `research/traces/2026-12-02_fuel-price-board-apply-reset.log`, dump build `research/dumps/build-22000268-full` (headers, bytecode).
> **Needed by:** "Fuel tank levels and tanker refills", "Prices sync", "Host decides fill amount and price when a client fuels a host customer".

## Summary

Covers the pump nozzle (pick up / put down; who holds which pump), the fuelling minigame on a customer car (amount, payment), the station's fuel tank and how it is refilled (PC order, tanker), the fuel sell price, and the fuel employee.
In co-op every player sees the same pumps, tank and price. Two players must not hold the same nozzle. The tank, the price and the money a fill-up earns must be decided once, on the host.
A full fill-up with payment is traced. **The customer pays immediately, inside `AFuelStation:FinishFuelMiniGame`, into `GSSPlayerState:AddMoney`; there is no cash-desk step.** The whole minigame, including the tank drain, runs in the `FuelMiniGame_C` widget on the fuelling player's machine. **The station tank is the local player's `ItemInventory`** (the same component as the wallet and the warehouse, from bytecode), so like those it is per player until the mod shares it. A fuel order and tanker pour is traced: the pour also writes the local player's `ItemInventory`, so on a client the tank only moves if the mod syncs it (`vehicles.md` has the tanker). Anything inferred from headers or call lists only is marked *(hypothesis)*.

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
| `AGSSPlayerState.ItemInventory` (0x320) `.CurrentFuelCapacity` / `MaxFuelCapacity` / `FuelState` | float, float, `EFuelState` (`IsOk`, `NoOk`, `NoFuel`) | **Station tank level.** Per player. Fuel BPs reach it as the local player character's `GSSCharacterBase.ItemInventory` and the employee also as `GSSPlayerState.ItemInventory`, so both point at one component *(hypothesis, strongly supported; a 100 L pour raised the PC's tank reading by exactly 100 L)* | `AddFuel` (tanker pour, employee), `GetAndRemoveFuelFromInventoryInDeltaTime` (player fill) |
| `AGSSPlayerState.ItemInventory.money` | float | **The wallet.** A fill pays here | `AddMoney` in `AIHumanBase_BP_C:Task Result` |
| `AGSSGameState.FuelEarnedMoney`, `FuelSpendMoney` (`AddFuelMoney`) | float | Fuel profit and loss stats | `AddFuelMoney` in `Task Result`; order |
| `AGSSGameState` popularity (happy/angry) | ? | Station renown | `UpdateHappyAngry(Count, Instigator, SourceOfRenown, HappyReason)` in `Task Result` |
| `AGSSGameState.ProductsInventory.CurrentFuelCapacity`, `AirportFuel`; save `FuelToDelivery` / `AirportFuelToDelivery` | float | Fuel ordered, not yet poured. `SetupDeliveryCars` moves it one to one into the tanker (traced) | `PC_FuelOrder:TryOrderFuel` (native), `AddFuel(-amount)` at tanker spawn |
| `AGSSWheeledVehicle.ItemInventory.CurrentFuelCapacity` on `OilTruck_BP_C` | float | Fuel in the tanker | `AddFuel(+amount)` in `SetupDeliveryCars`, `AddFuel(-0.166667)` per frame while pouring |
| `FuelMagazine_C.Open` | bool | Valve open; pouring waits for it unless a feature is owned (`CheckIfFeatureOwned`; on the traced save the player had to turn the wheel) | `FuelWheel_C:SimpleInteraction`, then its 3 s timeline |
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
   - `FuelStation_Bp_C:OnExtraMoney(ExtraMoney)` (S, BP event fired from native), `MAIN_NOTIFICATION_C:Construct`. The BP only shows the amount. The exe shows the bonus is the pump tip, inside `TotalMoney`: 10% of `SpentFuel` times the price (20% for a VIP) when the fill ends within 0.25 L of the target, with `TIP_TIMES` +1 added natively (`satisfaction.md`, "Pump tip").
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

The board is usable only once `UnlockableGameplayStuff.FuelPriceBoard` (`AFuelPriceBoard.IsPriceBoardUnlockedTag`) is unlocked in `ActionManagerSubsystem.UnlockableGameplayStuffStates`. Until then `FuelPriceBoard:IsInteractable` is false: no outline, and a click does nothing. `MainGame_FuelPriceBoardObjective` unlocks it when it starts, right after the quest step `MainGame_Q_46_O_01_BuyGarage` (`2026-12-02_workshop-restore-upgrade.log` 25.983). A save still on that step can't change the price (CoopProbe Ctrl+F12 shows the checks).

From `fuel-price-change_board.log`. A player edits the price on `FuelPriceBoard_BP_2` and accepts the popup. A customer was queued at `FuelStation_Bp_2`. The parameters come from `2026-12-02_fuel-price-board-apply-reset.log` (price lowered from 2.99 to 2.79 at 10.967 with two customers queued, reset at 20.018).

1. (0.967) `Action_LPM_Pressed`, `FuelPriceBoard_BP_C:CanBeInteractable`, `FuelPriceBoard:IsInteractable` (N), `FuelPriceBoard_BP_C:SimpleInteraction`, `Item:SimpleInteraction`. Then `OnSetMinigameActive`, `SetCloseStationVisiblity`, `K2_OnEndViewTarget` (camera to the board), reads of `DA_FuelData:GetDefaultFuelPrice` / `GSSGameState:GetFuelSellPrice`.
2. (2.417) Editing the digits: the arrows on `WBP_SingleFuelPriceBoardText_C` call `WBP_FuelPriceBoardWidget_C:DecreasePriceDigit`, `SetPriceDigit`, `GetFuelPriceFromDigits` (which reads `DA_FuelData:GetMinFuelPrice` / `GetMaxFuelPrice`) and `ShowMinMaxPopup` (apply-reset log 8.351). **Local widget state; nothing is applied while editing.**
3. (3.717) `FuelPriceBoard_BP_C:ShowConfirmationPopup` (S), `TrafficManagerSubsystem:GetFuelSellPrice`.
4. (4.750) Accept: `FuelPriceBoard_BP_C:OnPopupExitEvent(bAccepted)` (S) calls `WBP_FuelPriceBoardWidget_C:ApplyPrice` (S), which in one frame calls:
   - `FuelPriceBoard:OpenCloseAllFuelStations(bOpen=False)` (N). Closing **sends every customer queued for fuel home**: per customer `AIHumanBase_BP_C:GoToHome`, `AICharacterBase:GoToHome`, `TakeFuel_C:FinishBeginTask(TaskIgnore, FinishReason=SectionClosed)`, `ClearQueueTimer` / `RemoveNotification` / `QuitQueue`, `GoToHome_C:InitializeTask` / `StartTask`, and **a popularity point lost** (`Happy_Widget_C:OnHappyAngryUpdated`, `UpdateHappyAngry` showing 44, then 43). The traced price went down and both customers still left: `ApplyPrice` has no comparison, so this happens on every accepted change.
   - `OpenCloseAllFuelStations(bOpen=True)` (N).
   - `TrafficManagerSubsystem:SetFuelSellPrice(FuelType=GAS_STATION, NewPrice=2.79, BroadcastUpdate=True, ActionInstigator=<the WBP_FuelPriceBoardWidget_C, a transient object>)` (N). It clamps against `DA_FuelData`, fires `OnFuelDisplayPriceUpdated` on both board widgets and `MainGame_FuelPriceBoardObjective_C`, then `AISpawnPoint:OnTrafficImpactUpdated(int)` on every spawn point. **The price takes effect immediately** and changes customer spawn timing right away.
   - `FuelPriceBoard:OnPopupExit(bAccepted, bCloseMinigame)` (N).
5. (6.467) Leaving the board: `FuelPriceBoard:CancelMinigame`, `K2_OnBecomeViewTarget`, `OnSetMinigameActive`, `SetCloseStationVisiblity`, `FuelPriceBoard:SetupInteractionType`.

Reset (apply-reset log 20.018) takes the same shape: `ShowResetDefaultPopup`, `WBP_FuelPriceBoardDefaultPrice_C` Yes, `FuelPriceBoard_BP_C:OnPopupResetDefaultExitEvent`, `WBP_FuelPriceBoardWidget_C:ResetPrice`, `OpenCloseAllFuelStations(False)`, `(True)`, then `SetFuelSellPrice(GAS_STATION, 2.99, BroadcastUpdate=True, the same widget)`. 2.99 is the `DA_FuelData` default. Nobody was queued, so nobody left. The PC mode is the same board actor with `InteractionType` `FromPC`, set natively (no Blueprint calls `SetInteractionType`), so it goes through the same popup events *(hypothesis; no PC price setting was found to trace)*.

### Fuel order and tanker pour

From `2026-12-02_fuel-order-tanker-pour.log` (day 9 save). The PC Fuel tab read 60.267/200 L before the order. `vehicles.md` covers the truck's drive.

1. (18.003) The "100" button: `PC_FuelOrder:OnFuelAdded` (N). The amount being prepared is local widget state.
2. (20.721) Order: `PC_FuelOrder:TryOrderFuel` (N, no parameters), then in the same frame `GSSGameState_BP_C:DeliveryStatus`, `Money_Widget_WBP_C:MoneyUpdate` (minus animation), `QuestChallengeManager:StatUpdated` and `AchievementManager_BP_C:WriteAchievementToOnlineSubsystem` (the "Fuel Ordered" achievement). 100 L cost $225 ($2.25/L). The payment and the pending fuel are written natively; no `AddMoney` UFunction shows. Fuel and product deliveries have separate status lines, so a fuel order does not wait on a products truck.
3. (28.813) The ordinary spawn tick sends the tanker (`AIManager_BP_C:TrySpawnVehicle`, `OilTruck_BP_C:ReceiveBeginPlay`), then `AIManager:SetupDeliveryCars(Delivery_NBM_Gasoline_C, OilTruck_BP_C)` calls **`InventoryComponent:AddFuel(100)` on the truck's `ItemInventory` and `AddFuel(-100)` on `GSSGameState.ProductsInventory`**: the pending stock moves into the truck one to one. The driver gets `GoToFuelMagazine_C` (`InitializeTask`, `StartTask`).
4. (119.884) The truck parks: `GoToFuelMagazine_C:StartTask` again (from `BTT_DoActionTask`), `GSSGameState:CheckIfFeatureOwned`, `FuelPistolMagazine_C:UsePistol` / `EnablePistolLine` (the tanker's hose), `GSSFunctionLibrary:CreateObjectiveMarker` (on the valve wheel; the "Fuel delivery next to [STATION]" line comes from `CreateNotification` in the same branch). `OilTruck_BP_C:FadePouringSound` then runs every frame while it waits.
5. (324.824) The player clicks the valve: `FuelWheel_C:SimpleInteraction` (S), `LoadTaskIfNeeded`, `AICharacterBase:GetAICharacterState`, `GSSGameState:CheckIfFeatureOwned`, `FuelWheel_C:StartAnimation` and its 3 s `Timeline_0`.
6. (327.806 to 337.8) The pour starts in the frame `FuelWheel_C:Timeline_0__FinishedFunc` fires. Every frame a pair: **`AddFuel(-0.166667)` on the truck's `ItemInventory`, `AddFuel(+0.166667)` on the station tank** (the player's `ItemInventory`), plus `OilTruck_BP_C:SpawnPouringSound` once. That is 10 L/s at 60 fps, so 100 L take 10 s. The per-frame caller is muted; by bytecode it is `GoToFuelMagazine_C:TickObject` (`AmountOfFuelPerTick`, stops at `MaxFuelCapacity`).
7. (337.807) `GoToFuelMagazine_C:FinishBeginTask(TaskSuccess)`, `FuelPistolMagazine_C:UsePistol` / `EnablePistolLine` (hose away), the objective marker is destroyed. (340.990) `GoToFuelMagazine_C:CustomEvent_0`, then `FinishEndTask`, and the truck leaves.
8. After: the PC read 160.268/200 L, so all 100 L reached the station tank.

Noise: `InventoryComponent:AddMoneyInventory` lines are trunk loot; an autosave (116.381) and two hour ticks (159.364, 338.757) are unrelated.

## Hook points

Natives called from Blueprint bytecode can't be skipped (ADR 0002); the table blocks their Blueprint callers instead.

| Function | Pre/Post | Use |
|---|---|---|
| `FuelStation_Bp_C:SimpleInteraction` (S) | pre | **Shipped:** skipped for anyone else while the pump is held (`StationLocks`) |
| `FuelPistol_C:PistolUse` / `PutDownPistol` (S) | post | Lock claim and release, read through `AFuelPistolBase.PistolUser` (shipped as a poll). `PistolUse` also runs inside `OpenFuelEnter` and `StopMiniGame` |
| `FuelStation_Bp_C:OnPistolUserchanged` (S) | post | **Shipped** (`NozzleShare`): has every pump's `PistolUser` read on the next pass. The read itself is still a poll; *the hook is untested in game* |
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
| `UInventoryComponent.CurrentFuelCapacity` on the player's `ItemInventory` | poll | **Shipped:** tank level detector on both sides (twice a second, `FuelTankShare`). It also catches the tanker pour, whose per-frame `AddFuel` comes from task bytecode and can't be blocked |
| `WBP_FuelPriceBoardWidget_C:ApplyPrice` / `ResetPrice` (S) | pre | **Client:** block (done in `ClientAuthority`, 2026-12-03) and send `FuelPriceRequest` (new price, or default; not yet). A client must not run them: their close and reopen would send replica customers home and cost popularity locally. Covers both boards and, by bytecode, the PC mode |
| `FuelPriceBoard:OpenCloseAllFuelStations` (N) | none | Called from `ApplyPrice` / `ResetPrice` bytecode, so not blockable. Host-only by blocking those callers |
| `UTrafficManagerSubsystem:SetFuelSellPrice` (N) | post | **Host:** send the call. Done by call forwarding (`MirrorTables.cpp`, on with `RepeatHostEvents`): clients replay it with the host's `FuelType`, `NewPrice`, `BroadcastUpdate` and a null `ActionInstigator`, because the host's is a transient board widget. Only listeners and spawn timers react; spawn timers are inert on clients. The pilot doesn't skip the client's own calls, so `ApplyPrice` still needs the block above |
| `PC_FuelOrder:TryOrderFuel` (N) | pre | Top-level native from a button, so blockable. **Shipped (`FuelOrderForward`):** on a client it runs locally (it pays from the shared wallet), then the pending fuel it adds is moved to the host's |
| `FuelWheel_C:SimpleInteraction` (S) | pre | **Client:** skipped and forwarded to the host as action 14 (`FuelValve`); the host calls it on its own wheel (the host's driver waits on the host's valve, and the pour starts when the host's wheel timeline ends) |
| `FuelPistolMagazine_C:UsePistol(UserActor)` (S) | post (host) | **Shipped (`TankerHose`):** the tanker's nozzle and hose going out (park) and back (pour end, and at the truck's BeginPlay). The argument is recorded per nozzle; clients repeat the call on the replica's nozzle. `EnablePistolLine` is called from inside it, so it isn't hooked |
| `OilTruck_BP_C:SpawnPouringSound(Location, Sound)` (S) | post (host) | **Shipped (`TankerHose`):** once when the pour starts; its arguments go to clients. `FadePouringSound` runs every frame while the driver waits, so it isn't hooked |
| `GoToFuelMagazine_C:StartTask` / `FinishBeginTask` | post (host) | Truck parked, pour end. Not hooked: the hose and the tanker's fuel say the same |
| `GSSFunctionLibrary:CreateObjectiveMarker` (N) | call (client) | **Shipped (`TankerMarkers`):** the valve marker for a host tanker that waits for the valve, with the task's literal arguments; destroyed with `K2_DestroyActor` when the hose goes back |
| `UEmployee_Fuel_C:TickObject` | skip (client) | Employees run on the host only (`workers.md`) |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Pump lock (who holds which nozzle) | **host-arbitrated**, first claim wins. Shipped (`StationLocks`, protocol 6) | Pick-up skipped while another player holds it |
| Nozzle visuals for remote users | owner's input, relayed by the host. Shipped (`NozzleShare`, `NozzlePose`) | Move the nozzle to the holder's streamed pose and back; no gameplay |
| Minigame input (click, turbo, stop) | **client that holds the nozzle**; the whole minigame lives in its `FuelMiniGame_C` | Run it locally |
| Which host customer a client may fuel | **host** (`CustomerTask` with `TakeFuel_C` at that pump, nobody assisting). Shipped (`FuelClient`, `CheckoutHost`) | Stage the replica at the pump; send Serve while the nozzle is out (protocol 26); report the result |
| Fill amount and money earned | **host**. Shipped: the target comes from the host (`CustomerTask.fuel`), the client reports `CheckoutResult` with `money` and `spent_fuel`, and the host pays the money capped at `2 * spent * host price + 25`. Computing it on the host waits on the payout trace | Report `CheckoutResult` (with spent fuel) |
| Player money (wallet) | **host-owned, one shared wallet**. Shipped (`MoneyShare`) | Apply host totals |
| Fuel stats and popularity (`AddFuelMoney`, `UpdateHappyAngry`, `StatKeeper`) | **host** (side effects of `Task Result`, which runs only there) | Display only |
| Station tank level (`CurrentFuelCapacity` on the player's `ItemInventory`) | **host-owned**. Shipped (`FuelTankShare`): every side polls it; clients send changes as deltas (their own fills, a tanker they ordered), the host applies them with `AddFuel` and broadcasts the level. Gas station tank only | Report deltas; `AddFuel` to the host's level |
| Customer finishing `TakeFuel`, leaving, the queue moving up | **host** | Replicated AI (`customers.md`) |
| Fuel sell price | **host-owned** (any player may request it) | Block `ApplyPrice` / `ResetPrice`, send `FuelPriceRequest`; apply the host's `SetFuelSellPrice` (piloted as a forwarded call, null instigator). Editing the digits and the min/max checks are local UI |
| Queued fuel customers leaving on a price change, and the popularity they cost | **host** (side effect of `OpenCloseAllFuelStations(False)`, traced) | Nothing; the customers leave via replicated AI and popularity comes with the popularity sync |
| Buy price / daily curve (`GetFuelBuyPrice(Type, DayOffset)`) | deterministic from the synced day | Read-only |
| Fuel order | the ordering machine pays (native widget, like product orders; the day's buy price, $2.25/L in the trace) and its game moves the amount into `ProductsInventory`. **Host** holds the pending gas station fuel (`FuelOrderForward`) | Take its own new pending fuel out and send it to the host. Airport orders stay local |
| Tanker spawn, route, pour | **host** (spawn sync of `OilTruck_BP_C` and driver, `vehicles.md`) | Replica truck; valve click forwarded to the host (shipped, action 14) |
| Customer target amount (`FuelAmount`) | **host** (spawn RNG). Shipped in `CustomerTask.fuel` (protocol 22) | Copied onto the replica |
| Fuel employee | **host** | Pump AI suppressed; see the pump via lock state (employee as user) |
| Achievements (`FuelFinished_AchievementEvent`) | the fuelling player's machine | Local, not synced |

## Sync design (draft)

### Implemented: pump lock (protocol 6, `game/shop/StationLocks`)

- Each side watches its registered pumps through the nozzle: `AFuelStation.Pistolet` (child actor component), its `ChildActor` (the `FuelPistol_C`), then `AFuelPistolBase.PistolUser`. Taking the nozzle claims the pump on the host (`LockClaim`); putting it back releases it.
- The host keeps the lock table (first claim wins) and broadcasts `LockState`. Tested with two instances.
- `FuelStation_Bp_C:SimpleInteraction` is skipped (ADR 0002) for anyone else while the pump is held. The skip is logged once; there is no in-game message.

### Implemented: fuel price (protocol 30, `game/shop/FuelPriceShare`)

- **A client's change:** `WBP_FuelPriceBoardWidget_C:ApplyPrice` and `ResetPrice` are skipped on clients (they replace the two `ClientAuthority` rules, so this holds with or without shared customers). The client sends action 13 with the widget's `Fuel Type` and `FuelSellPrice` (the price Set would apply), or reset.
- **On the host:** the host finds its own board of that fuel type, writes the price into its sign widget's `FuelSellPrice` (`AFuelPriceBoard.PriceBoardWidgetRef`) and calls that widget's `ApplyPrice` (or `ResetPrice`). The host's pumps close and reopen and its queued fuel customers leave, exactly as for the host's own change. The `SetFuelSellPrice` inside reaches clients through call forwarding.
- **Signs:** the forwarded `SetFuelSellPrice` did not redraw the client's signs (tested 2026-12-03: the host set 2.89, the client's sign kept 2.99). A likely cause is that the field mirror's copy of `FuelSellPrices` lands first, so the repeated call sees no change. Every machine now checks each board once a second, and right after a change. It compares `GetFuelSellPrice(FuelType)` with the board's `CurrentDisplayPrice` and with the price it last drew there. On a difference it sets `CurrentDisplayPrice` and the sign's `FuelSellPrice`, then calls `SetFuelPriceFromFloat(price, DoAnimation=false)` and `UpdateActivePrice`. A board whose `bMinigameActive` is set is left alone while it is being edited.
- **Refused or timed out:** the client redraws its signs with the price in use, so the digits it typed don't stay up.

### Implemented: clients fuel host customers (protocols 21-22, `game/shop/checkout/FuelClient`, `CheckoutHost`)

- Without a customer in the pump's queue the nozzle can't be picked up, because `SimpleInteraction` needs `GetCurrentUser`. Every 0.5 s, and on the tick after a `CustomerTask` for a pump task or a staged customer arrives, the client takes the first host customer whose `TakeFuel_C` task aims at the pump, gives its replica a `TakeFuel_C` task, calls `AddToQueue`, points the replica's `AICharacterBase.Vehicle` at its replica car and makes the replica own that car (`SetOwner`).
- The pump's click casts the current user's `Vehicle`, then a child actor component's `ChildActor`, to `FuelEnter`. The game drops the fuel cap from a car whose `AGSSWheeledVehicle.VehicleOptymalizeType` isn't fuel, so the host sends the car's setup in `CustomerSpawn` (protocol 21) and the client sets it before `FinishSpawningActor`. Staging also calls `VehicleInteractMode(true)`.
- `FuelEnter_00_C:SimpleInteraction` only opens the minigame when the owner's state is `EAIState::Wait` (0). A replica reads 2, so the client returns 0 for staged replicas. The target comes from `FuelAmount`, sent in `CustomerTask` (protocol 22). The replica is kept at the head of the queue until the fill is reported.
- The replica's `TakeFuel_C` queue, movement and notification functions are blocked. `FinishFuelMiniGame` calls `OnFinishedTask` on the replica, whose `Task Result` is blocked and sent as `CheckoutResult`. The host checks the customer still has `TakeFuel_C` at that pump and isn't served by the host player or an employee, then calls `OnFinishedTask` with `FUEL_CUSTOMER_SERVED` and `FinishBeginTask`.
- **Served on the host (protocol 26):** while the client's nozzle is out at a pump holding a host customer (`PistolUser` set), `FuelClient` tells the host with the Serve action, and the host sets the client's puppet as the assistant of the real `TakeFuel_C`. These are the moments the game calls `StartAssistant` and `StopAssistant` itself (pick-up and put-down above). A finished fill puts the nozzle down after `Task Result`, so it sends no stop; putting the nozzle back without filling does. Tested 2026-12-03 (`gsscoop-host-20261203-003325.log`): marked as served at the nozzle pick-up (00:34:03.8), no stop during the fill, paid 65.68 at 00:34:12.4. Putting the nozzle back without filling is not tested yet.
- The client's own tank drains during the fill; that change reaches the host's tank as a `TankDelta` (see the shared tank below). The money is still what the client's game computed, now with the synced price, and the host caps it (below).

Pump ids: level pumps live in `Logic_Main` and keep their object path on every machine (`FuelStation_Bp_2`; `world.md`), and `EntityRegistry` registers them by class. Pumps from upgrade sublevels are an open question in `building.md`.

### Implemented: shared fuel tank (`TankLevel` 64, `TankDelta` 65, `game/shop/FuelTankShare`)

- **What is read:** `GSSCharacterBase.ItemInventory` of the local player's pawn (`CurrentFuelCapacity`, `MaxFuelCapacity`), the component the minigame drains and the tanker pours into (bytecode). `FuelState` is left to the game: every change goes through `InventoryComponent:AddFuel`, which keeps the level within the capacity and fires `OnFuelUpdated`, so the gauges and the state follow.
- **Every side polls it twice a second** (`core/sync/FuelTankSync`, the first reading is the baseline). The host broadcasts `TankLevel` when its level or capacity changed: its own fills, its tanker pour (task bytecode, unblockable, so only seen through the level), its fuel employee. A client sends what its game changed as `TankDelta`: its own fills of host customers, and anything else that moved its tank.
- **Host on a delta:** reads its tank, calls `AddFuel` with the delta kept between 0 and the capacity, reads back and broadcasts the result, so a client that drained more than the host had is put back in line.
- **Client on a level:** first reports a local change made since the last poll, then copies the host's capacity into `MaxFuelCapacity` if it differs (so `AddFuel` isn't clamped), then calls `AddFuel(host - local)`. A level that arrives before the pawn exists is held and applied once the tank reads. Joining players get the level in `on_join`. A new pawn (a different `ItemInventory`) starts a new baseline and gets the host's last level again.
- **Only the gas station tank.** The airport tank is `GSSCharacterBase.AirplaneItemInventory` by header, but nothing in it is traced (who fills it, whether it is saved), so it isn't synced. The messages carry the `EFuelMagazine` value, and the host and clients ignore anything but `GAS_STATION`.
- `[Sharing] ShareFuelTank` (default on). Not tested in game yet.

### Implemented: a client turns the tank valve (action 14, `game/shop/FuelValve`)

- The tanker's driver waits on the host, and `FuelWheel_C:SimpleInteraction` looks for it in `GSSGameState.Pawns` (bytecode), so a client's own click would find nobody. On a client that shows the host's customers, the click is skipped (ADR 0002) and the wheel's world position goes to the host as action 14. The wheel is a child actor of `FuelMagazine_C`, so its name isn't stable; the host takes its nearest live `FuelWheel_C` within 5 m.
- The host calls `SimpleInteraction` on that wheel with its own pawn, as if its player had clicked, and accepts if the wheel's `Timeline_0` is playing afterwards. The pour then raises the host's tank, which reaches the client as `TankLevel`. On accept the client plays `FuelWheel_C:StartAnimation` on its own wheel, for the look only.
- Started with `ShareFuelTank` and `ShareCustomers` (without shared customers a client has its own tanker and its own valve). The `Pawn` the host passes is a guess from the traced click; untested.

### Implemented: the tanker hose on clients (`TankerHose` 67, `game/shop/TankerHose`)

The hose and the pour sound come from the tanker driver's `GoToFuelMagazine_C`, which only the host runs, so a client's replica tanker showed neither.
- **What the game calls (trace and bytecode):** at BeginPlay, at park (119.884) and at the end of the pour (337.807), `FuelPistolMagazine_C:UsePistol(UserActor)` on the nozzle, the `ChildActor` of the truck's `Pistolet` component. Its ubergraph calls `EnablePistolLine(bool)` itself, attaches the nozzle (`K2_AttachToComponent`, to `FuelMagazine_C.FuelPlace` or the vehicle's `Mesh`) and sets the hose's `SplineFuelMagazine_C.FuelMagazine`. The pour sound is `OilTruck_BP_C:SpawnPouringSound(Location, Sound)`, once when the pour starts; `FadePouringSound` runs every frame while the driver waits. The trace has no parameters for these calls. *Hypothesis (bytecode props):* `UserActor` is the station's `FuelMagazine_C` (`AICharacterBase.TargetActor`) to put the hose out and the tanker (`AICharacterBase.Vehicle`, or self at BeginPlay) to put it back. The mod doesn't depend on that: it records whatever the host passed.
- **Host:** post hooks record the last `UsePistol` argument per nozzle and the last `SpawnPouringSound` arguments per tanker (also outside a session, so a tanker that parked before the session is known; without a record the nozzle's attach parent stands in). Every 0.25 s, and on the tick after either hook fires, for each `OilTruck_BP_C` among the shared customer cars (looked for every 2 s and whenever a hook fires): the hose is out when that argument is a live actor that isn't a vehicle; it is pouring while the tanker's own `ItemInventory.CurrentFuelCapacity` went down in the last 0.75 s. A change goes to everyone as `TankerHose` (67: `u32 tanker` (the car's id from `CustomerSpawn`), `u8 flags` (1 hose out, 2 pouring, 4 gone), `str target` (the class path of what the nozzle went to), `vec3 target_pos`, `str sound` (the sound asset path), `vec3 sound_pos`); joiners get every tanker's state. Logs `tanker N: hose out to FuelMagazine_C, pouring`.
- **Client** (with the host's customers shown): calls `UsePistol` on its replica's nozzle with its own nearest actor of the target's class within 10 m of the host's (hose out), or with the replica itself (hose back); `SpawnPouringSound` with the host's arguments when pouring starts and `FadePouringSound` when it stops. A new replica starts stowed (its own BeginPlay ran `UsePistol`), so a joiner mid-pour gets the hose and the sound once its replica spawns. At session end the hose is put back and the sound faded. Logs `host tanker N: replica hose out`, `pour sound on` / `off`.
- `FuelValve` is unchanged: the click is still made on the host's wheel, and the host's pour then shows here through this message and the tank through `TankLevel`.
- **"Fuel delivery next to [STATION]":** the driver's task also creates this side notification (`GSS_Notification_Manager:CreateNotification`, `ENotificationType::FuelDelivery` = 3) when it parks. A client shows the same line while any host tanker has its hose out and removes it when none has (`game/ui/hud/SideNotifications`). Logs `fuel delivery notification shown for the host's tanker` / `removed`.
- **The valve marker (asset export, below):** clients make the driver's `CreateObjectiveMarker` call themselves (`game/shop/TankerMarkers`). While a host tanker waits for the valve (`core::waits_for_valve`: hose out, target `FuelMagazine_C`, no automatic valve), the client takes its own `FuelMagazine_C` that the hose went to (nearest within 10 m of the host's), reads `FuelWheel.ChildActor` and calls `GSSFunctionLibrary:CreateObjectiveMarker` with the task's own arguments; the marker class is loaded in the background first if nothing has loaded it. The marker is destroyed (`K2_DestroyActor`, as the task does) when the hose goes back or the tanker is gone, when the host's tankers stop being shown, and at session end. The notification follows the same rule now, so with `Automatic_Valve` owned neither shows, as on the host. The client asks its own `GSSGameState:CheckIfFeatureOwned(Automatic_Valve)`; `UnlockedFeatures` is mirrored from the host with `ShareBuilding` (`building.md`). Logs `the station tank's valve is turned by hand` (or `the automatic valve is owned here: ...`), `host tanker N waits for the valve: objective marker shown`, `host tanker N: objective marker removed`, and once per failure `host tanker N: could not mark the station tank's valve (...)`.
- **What the task does (CUE4Parse export of `GoToFuelMagazine.uasset` with `tools/AssetExport`, ubergraph offsets):** `StartTask` (1125) checks the driver is within 150 cm of the magazine's waypoint, then `CheckIfFeatureOwned('Automatic_Valve')` (1652). Owned: `IsPlayerInteractionNeeded = false` and `UsePistol(TargetActor)` only. Not owned: `IsPlayerInteractionNeeded = true`, `UsePistol(TargetActor)`, `CreateNotification(true, 3, 0)` (2395), then, if `TargetActor` casts to `FuelMagazine_C`, `MarkerFuel = CreateObjectiveMarker(Instaginator = FuelWheel.ChildActor, ObjectiveMarker_BP_C, identity transform, Actor = FuelWheel.ChildActor, Outline = 1000.0, Marker = 1000000.0, DelayActivated = 0.0)` (2533). The class import is `/Game/Blueprints/Events/ObjectiveMarker_BP.ObjectiveMarker_BP_C`. `FinishBeginTask` (2777) calls `CreateNotification(false, 3, 0)`; on success or `TaskIgnore` (states 0, 1) the end-of-pour path (238) calls `UsePistol(the truck)` and destroys `MarkerFuel`, on state 2 it destroys `MarkerFuel` and calls `FinishEndTask`. So marker, notification and hose-out start and end together, and the marker stays during the pour. `TargetActor` is always a `FuelMagazine_C` (`FindAndAddAsCustomer(FuelMagazine_C, PlaceableActors)`, 762).
- Started with `ShareCustomers` (the replica tankers come with it). *Untested in game:* that the client's marker appears and goes at the same moments as the host's, and that `CreateObjectiveMarker` from the mod places it on the client's wheel as it does for the task. *Hypothesis:* `Instaginator` is only the world context.

### Implemented: a client's fuel order (`FuelOrder` 66, `game/shop/FuelOrderForward`)

A client's fuel order pays from the shared wallet, but its spawn tick is skipped (`ClientAuthority`), so no tanker comes. The same answer as products (`orders.md`, `OrderForward`):
- **Client:** a hook on `PC_FuelOrder:TryOrderFuel` (let through) reads the widget's `MagazineType` and `AmountToOrder` and remembers `GSSGameState.ProductsInventory.CurrentFuelCapacity`. For 30 s any growth there is taken out (`AddFuel(-x)`, or a direct write if `AddFuel` clamps) and sent as `FuelOrder` (66: `u8 magazine`, `f32 litres`).
- **Host:** adds the litres to its own `ProductsInventory` the same way, so a tanker that spawns takes them along (`SetupDeliveryCars` moves pending fuel into the truck one to one, traced), and holds the order for 90 s (`core/sync/FuelOrderSync`, `HeldFuel`). Every 0.5 s it reads the pending fuel: a drop is fuel a tanker took, charged to the oldest client orders first. What is still pending when an order is due is poured straight into the station tank with `AddFuel`, as far as it has room, and taken out of the pending fuel; what doesn't fit stays pending for the next tanker. The tank change reaches clients as `TankLevel`. Held orders that are still pending at a session end stay in the host's pending fuel.
- **Host queues the tanker** (`DeliveryQueue`, as for products in `orders.md`): it appends `OilTruck_BP_C` to `AIManager.ComingVehicles` unless one is already queued or a tanker is on the road (`GSSGameState.Vehicles`; it waits for that one to go). Logs `queued a fuel tanker for the client's order: ComingVehicles was X, now Y`, then `fuel tanker OilTruck_BP_C is on its way, N s after this mod queued it` when it spawns. 2026-12-04 client test: without this, 100 L waited in the host's pending fuel and no tanker came, so pending fuel alone doesn't bring one. *Hypothesis:* `ComingVehicles` is the queue the spawn tick serves (bus event and the trucks' `ReceiveDestroyed` add to it, bytecode); untested in game.
- **Waiting for a queued tanker:** an order that is due while a tanker (the mod's or the game's) still waits in `ComingVehicles` is held until that tanker has been queued for 300 s (`core::VehicleCall::worth_waiting`), logged once as `client fuel orders (X L) are due, but the fuel tanker has waited in ComingVehicles for N s and the game hasn't sent it; waiting for it up to 300 s before pouring them into the tank`. A tanker that spawns meanwhile takes the fuel (`left with a tanker`).
- The pour fallback stays, with the reason logged (`still pending after N s: ...`, which says whether the tanker is still in `ComingVehicles`, left it without spawning, or was never queued, and adds `(GSSGameState.bSpawnNewVehiclesIsBlocked is set)` when that flag is on). If the pending fuel is empty after it, the mod's own queue entry is taken out again so no tanker comes. That tanker could only bring pending fuel, and the pour took the order out of the pending fuel first, so a late tanker can't deliver it twice.
- **2026-12-04 03:07 test** (`gsscoop-host-20261204-030748.log`, since deleted; the lines were copied before): the host queued the tanker at 03:10:07.811 (`ComingVehicles was empty, now OilTruck_BP_C`), and at 03:11:37.887 the fallback warned `100.0 L still pending after 90 s: the fuel tanker this mod queued 90 s ago never spawned; the queue didn't work`. No `left ComingVehicles` warning came before it, so the entry was still queued: the game hadn't sent the tanker in 90 s, while in the 00:43 test the same queue brought it in 1.0 s. Why is open (the spawn tick is native; a Host tools sandstorm ran from 03:10:19 to 03:10:26). The fallback then poured the 100 L and took the entry out, so no tanker came with that fuel and nothing was counted twice. The tanker seen on a client that day was most likely the 00:43 one, whose valve the client turned at 00:46:20. The old wording ("never spawned") was wrong for a tanker still in the queue.
- **Host order probe:** `PC_FuelOrder:TryOrderFuel` on the host runs the same `OrderProbe` as a products order (`orders.md`), with `ComingVehicles` and `VehiclesToSpawn` in full.
- **Only the gas station.** An airport order (`MagazineType` 1) is left to the client's game; it writes `GSSGameState.AirportFuel`, which isn't watched.
- **No refusal.** The game's answer to a second fuel order while a tanker is out is untraced, so a client's order is never refused for the host's tanker.
- Switched on with `ShareFuelTank` and `ShareCustomers`, like the valve; no new setting.
- *Hypotheses:* that the client's `TryOrderFuel` fills `ProductsInventory.CurrentFuelCapacity` at all (the trace saw it only through `SetupDeliveryCars` taking it; if not, the client logs `client fuel order: nothing reached this game's pending fuel`); that `MagazineType` is the magazine being ordered for; and that `OrderFuel(Vehicle)` queues the tanker in `ComingVehicles` the way the mod now does (`VehicleToSpawn` is a `DT_TruckDelivery` row name; `VehiclesToSpawn` looks like the customer car pool).

### Implemented: host check of a client's fill payout (`CheckoutResult.spent_fuel`, `CheckoutHost`)

- `CheckoutResult` now carries `spent_fuel`: the client reads `FuelMiniGame_C.CurrentFuel` from the minigame whose `AICharacter` is the replica, while `Task Result` runs inside `StopFuel` (registers send 0).
- The payout formula is native (`FinishFuelMiniGame`) and the traces carry no parameters, so the host can't compute it. It reads its own price (`TrafficManagerSubsystem:GetFuelSellPrice` with the pump's `FuelType`), logs litres, price, litres times price and the client's money, and pays the client's money up to `2 * litres * price + 25`. Above that it pays the cap and warns. The logged pairs are meant to settle the formula; the payout trace below is still open.

### Implemented: nozzle visuals for remote users (`NozzlePose`, `game/shop/NozzleShare`)

- **How the nozzle hangs (bytecode):** the `FuelPistol_C` is the `ChildActor` of the pump's `Pistolet` component. `FuelPistol_C`'s ubergraph moves it with `Actor:K2_AttachToComponent`: to the player (`GSSPlayerCharacter.FirstPersonCameraComponent`, `Character.Mesh`) on pick-up, to the car's `FuelEnter` while fuelling (`AddPistolOffsetWhenConnected`), and back to `FuelStation.Pistolet` with `K2_SetActorRelativeLocation` / `Rotation` on put-down. The hose is the pump's `FuelStation_Bp_C.FuelCable` (`UCableComponent`); the pump's ubergraph calls `CableComponent:SetAttachEndTo`, and the nozzle has a `PistolCableLocation` component for its end. `PistolUserChanged` turns the cable's tick on and a timer (`DisableCableTick`) turns it off again, so on other machines the hose is frozen.
- **Sender:** every 1/20 s each side reads the nozzles its player holds; every pump is read 4 times a second and right after `FuelStation_Bp_C:OnPistolUserchanged`, to notice a pick-up. While `PistolUser` is the local pawn (in hand or in a car's fuel cap), it sends the nozzle's world pose as `NozzlePose` (unreliable, through `PoseGate`, so a still nozzle is resent once a second). When it is back, one reliable `NozzlePose` with `held = false`. A client sends to the host; the host shows it and relays it to the other clients with `sender` set.
- **Receiver:** `NozzleTable` (core) keeps who holds which nozzle and drops a pose older than the last one from that player, so a late unreliable pose can't undo the reliable release. A held pose for a pump the lock gives to someone else is dropped. On the first pose the nozzle's world pose and collision are recorded, collision goes off and the hose's tick goes on. The nozzle stays attached to `Pistolet` and is placed at the interpolated pose every frame (`K2_SetActorLocationAndRotation`, teleport), so the hose follows it.
- **Put back** on release, when the holder leaves, after 4 s without a pose, and at session end (also on map load): the recorded pose and collision come back. Its parent never changed, so this restores the relative transform exactly. The hose ticks 3 s more to hang down, then goes back to its old tick state (left on if the local player took the nozzle meanwhile); at session end it is left ticking.
- **The pump's own timer:** `PistolUserChanged` sets `StopCableTickTimerHandle` to `DisableCableTick` after a local use. If another player takes the nozzle before it fires, it stops the hose mid-hold and the hose stays drawn stretched out to the holder's last pose (seen 2026-12-15 on host and client). So the hose's tick is checked 4 times a second while the nozzle is shown and while it settles, and turned back on.
- A nozzle the local player holds is never touched. If the hose's end is not tied to the nozzle when it is first moved, it is tied with `SetAttachEndTo(nozzle, PistolCableLocation)` and logged.
- Off when `ShowOtherPlayers` is off. Not tested in game yet.

### Implemented: watching another player's fill-up (`FuelProgress` 246, `game/shop/checkout/CheckoutWatch`)

- **Sender:** four times a second, while the local pawn is a pump nozzle's `PistolUser`, `WatchReads` looks for that pump's `FuelMiniGame_C` (`running_fill`, at most twice a second, since it walks every object; then kept) and sends `CurrentFuel` and `TargetFuel` unreliably; one reliable `active = false` when the fill ends. The host relays it with `sender` set.
- **Watchers:** the player's name tag gets `Fuelling: 12.3 of 40.0 L` within 20 m, and the puppet turns to the nozzle (in the car's fuel cap while fuelling, placed there by `NozzleShare`). 3 s without a message ends it. Logs: sender `sharing this fill-up at FuelStation_Bp_2 with the other players (target T L)` and `the fill-up at ... ended at L L`; watcher `player N is fuelling at ...` and `player N stopped fuelling at ...: L L`; each update with `ExtraLogging=fuel`.
- The pump has no display of its own, so the counter is shown on the name tag; no pour sound plays on the watcher's pump. Off when `ShowOtherPlayers` is off. *Untested in game.*

### Next messages

| Message | Dir | Channel | Fields |
|---|---|---|---|
| FuelPriceRequest | C to H | reliable | `u8 fuelType`, `u8 reset`, `f32 newPrice` |
| FuelPrice | H to all | reliable | `u8 fuelType`, `f32 sellPrice`, `f32 boardDisplayPrice`. The forwarded `SetFuelSellPrice` pilot may replace it: with `BroadcastUpdate=True` the replay already fires the boards' `OnFuelDisplayPriceUpdated` |
| JerryCanFuel | H to all | reliable | `u32 itemId`, `f32 fuel` |

Join-in-progress needs the airport `TankLevel` once that tank is mapped (the gas station level, the price and the pump locks already come on join).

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
- [x] Price change from the PC (`FromPC`)? Same board actor and popup events: `ApplyPrice` / `ResetPrice` are only reached from `FuelPriceBoard_BP_C` and `FuelPriceBoard_big_BP_C` (bytecode). Blocking those two covers both modes *(hypothesis; no PC price setting was found, so still untraced)*.
- [x] Does a price change send queued customers home even when the price went down? Yes: `ApplyPrice` calls `OpenCloseAllFuelStations` with no comparison (bytecode). Intended or not, co-op only has to keep it on the host.
- [x] Which `UInventoryComponent` is the station tank? The local player's `ItemInventory`, the wallet and warehouse component (`Employee_Fuel_C` reads it as `GSSPlayerState.ItemInventory` and drains it as `GSSCharacterBase.ItemInventory`; `WBP_FuelBeforeTanking_C.CurInventory` is the player character's). So it is per player.
- [x] Does `GetCurrentUser` read `PistolUser`? No. It returns the customer at the head of the pump's queue (`FuelClient` relies on that); the lock reads `PistolUser` itself.
- [x] Is `FuelStation_Bp_N` naming stable across machines? Yes for level pumps (`Logic_Main`, entity registry test). Built pumps: `building.md`.
- [x] **Does pending fuel alone bring a tanker?** No (2026-12-04 client test: 100 L pending, no tanker). The host now queues one in `ComingVehicles`.
- [x] **Does the queued tanker come?** Yes in the 2026-12-04 00:43 test (`fuel tanker OilTruck_BP_C is on its way, 1.0 s after this mod queued it`, `100.0 L left with a tanker`). In the 03:07 test it stayed in `ComingVehicles` for 90 s.
- [ ] **Why does the game sometimes hold a queued tanker?** `AIManager:TrySpawnVehicle(SpawnPoint)` is native. If it happens again, the fallback line says whether `bSpawnNewVehiclesIsBlocked` was set; otherwise a blocked spawn point is the next guess.
- [ ] **Airport tank.** Is `AirplaneItemInventory` the airport magazine, who fills it, and is it saved? Until then only `GAS_STATION` is shared.
- [ ] **Trace: payout and fill end** (blocks "Host decides fill amount and price when a client fuels a host customer"). With GSSTracer parameter logging, fuel one customer three times: stop short of the target, stop on it, overfill with turbo. Also walk away mid-fill once. Watch `FuelStation:FinishFuelMiniGame` (`SpentFuel`, `TargetFuel`), `FuelStation_Bp_C:OnExtraMoney`, `AIHumanBase_BP_C:OnFinishedTask` (`TotalMoney`, `TaskResult`, `RenownReason`), `GSSPlayerState:AddMoney`, `FuelMiniGame_C:ForceStopFuel`, `FuelMiniGame_C:StopFuel`, `TrafficManagerSubsystem:GetFuelSellPrice`. Answers: money as a function of spent fuel and price, what counts as a failed fill, and whether `ForceStopFuel` reaches `FinishFuelMiniGame`.
- [x] **Trace: fuel order and tanker.** Done (`2026-12-02_fuel-order-tanker-pour.log`; see Flow). The order pays natively; `SetupDeliveryCars` moves the amount from `ProductsInventory` into the truck; after the valve the pour adds 10 L/s to the local player's `ItemInventory` (60.267 to 160.268 L). The tank only syncs if the mod sends it.
- [x] **Trace: price parameters.** Done for the board (`2026-12-02_fuel-price-board-apply-reset.log`): `ApplyPrice` and `ResetPrice` both close (`bOpen=False`, queued customers go home, popularity drops), reopen, then call `SetFuelSellPrice(GAS_STATION, price, BroadcastUpdate=True)` with the transient board widget as `ActionInstigator`. Forwarding `SetFuelSellPrice` alone is right for the price; the close and reopen stay host-only. The `FromPC` path is still unrecorded.

### Deferred

- `UEconomyTracker:FuelSold` inside `AddMoney`: economy stats, host-only either way.
- Jerry-can fills (`PutJerryCan`, `JerryCan:SetFuel`): per player, nothing shared. The pump's Blueprint only waits 3 s and calls `JerryCan:SetFuel(MaxFuel)`; if a native part draws from the station tank, a client's draw reaches the host once as a `TankDelta`. Pouring a can into Rudy is shared (`vehicles.md`, "Implemented: Rudy's fuel"). The fuel employee trace lives in `workers.md`.
- Minigame records (`FuelStrike`, `NumberOfFuelRecords`): station stats on the game state; the host's values are what the save keeps.

## Sources

- Traces: `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (lines ~646-1026), `2026-12-01_fuel-price-change_board.log` (0.97-6.5 s), `2026-12-01_fuel-up-with-payment.log` (0.87-20.7 s; payout at 6.901), `2026-12-01_register-checkout.log` (summary), `2026-12-02_fuel-order-tanker-pour.log` (18.0-341 s; spawn 28.813, pour 327.806-337.807), `2026-12-02_fuel-price-board-apply-reset.log` (5.2-22.2 s; apply 10.967, reset 20.018)
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`): `GSS2.hpp` (`AFuelStation`, `AFuelPistolBase`, `AFuelEnter`, `AFuelPriceBoard`, `AInteractableActor`, `AJerryCan`, `AGSSGameState`, `AGSSPlayerState`, `AGSSCharacterBase`, `AAICharacterBase`, `UInventoryComponent`, `UTrafficManagerSubsystem`, `FTrafficManagerData`, `UDA_FuelData`, `UPC_FuelOrder`, `UAddGasStationFuelGameAction`, `UGlobalEventSubsystem`, `UEconomyTracker`, `FGameStateSave`), `GSS2_enums.hpp` (`EFuelMagazine`, `EFuelState`, `EPriceBoardInteractionType`, `ETaskResult`, `ERenown_Reasons`)
- Bytecode (`research/dumps/build-22000268-full/bytecode/`): `FuelMiniGame_C`, `Fuel_Place_Holder_C`, `FuelStation_Bp_C`, `FuelPistol_C`, `WBP_FuelBeforeTanking_C`, `WBP_FuelPriceBoardWidget_C`, `FuelPriceBoard_BP_C`, `FuelPriceBoard_big_BP_C`, `Employee_Fuel_C`, `FuelWheel_C`, `FuelMagazine_C`, `GoToFuelMagazine_C`, `OilTruck_BP_C`, `AIManager_BP_C`
- Mod: `mod/GSSCoop/src/game/shop/StationLocks.cpp`, `game/shop/checkout/FuelClient.cpp`, `game/shop/checkout/CheckoutHost.cpp`, `game/shop/checkout/RemoteCheckout.cpp`
