# Fuel pumps

> **Status:** draft.
> **Sources:** `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (9.68-11.6 s), `research/traces/2026-12-01_fuel-price-change_board.log`, `research/traces/2026-12-01_fuel-up-with-payment.log`, dump build `research/dumps/build-22000268`.

## Summary

Covers the pump nozzle (pick up / put down; who holds which pump), the fuelling minigame on a customer car (amount, payment), the station's fuel tank and how it is refilled (PC order → delivery truck), the fuel sell price, and the fuel employee.
In co-op every player sees the same pumps, tank and price. Two players must not hold the same nozzle. The tank, the price and the money a fill-up earns must be decided once, on the host.
A full fill-up with payment is traced. **The customer pays immediately, inside `AFuelStation:FinishFuelMiniGame`, into `GSSPlayerState:AddMoney`; there is no cash-desk step.** The whole minigame, including the tank drain, runs in the `FuelMiniGame_C` widget on the fuelling player's machine. Tank refills (PC order, delivery) and the fuel employee are not traced yet. Anything inferred from headers only is marked *(hypothesis)*.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AFuelStation` (`/Script/GSS2.FuelStation`) → `FuelStation_Bp_C` (`/Game/Blueprints/Buildings/FuelStation/FuelStation_Bp`) | native → BP | The pump. It owns the nozzle (`Pistolet` child actor), the fuelling speed, the jerry-can slot, the per-frame drain (`GetAndRemoveFuelFromInventoryInDeltaTime`) and the payout (`FinishFuelMiniGame` → `OnExtraMoney`) |
| `AFuelPistolBase` → `FuelPistol_C` (`.../FuelStation/FuelPistol`) | native → BP | The nozzle. `PistolUse` / `PutDownPistol`, `PistolUser`, the car's fuel cap it is in. `StartMiniGame` / `StopMiniGame` are BP events called by the minigame widget |
| `AFuelEnter` → `FuelEnter_00_C` → `FuelEnter_<Car>_C` (`/Game/Blueprints/Vehicles/VehicleParts/FuelEnters/`) | native → BP | A car's fuel cap (a vehicle part, one BP per car model). Clicking it with the nozzle (`SimpleInteraction` → `OpenFuelEnter`) creates the minigame. It holds `FuelMinigameWidgetClass` |
| `UFuelMinigameWidget` → `FuelMiniGame_C` (`/Game/Blueprints/Widgets/MiniGames/FuelMiniGame`) | native → BP | **The minigame and its driver.** `CurrentFuel` / `TargetFuel`. Its tick runs the drain *(hypothesis: the muted caller)*. `SPACE` / `StopTurbo` → `TurboSpeed(bool)`; `StopFuelingLPM` (and probably `ForceStopFuel`) → `StopFuel` → `FinishFuelMiniGame`. Children: `FUEL_AIR_CLOCK_C` (gauge), `Fuel_Place_Holder_C`, `FuelMiniGame_Score_C` |
| `WBP_FuelBeforeTanking_C`, `WBP_FuelStatus_C`, `MiniGames_Tutorial_C` | BP widgets | The HUD shown while holding the nozzle, including the tank gauge (`Fuel_Slider`, `ALARM_ANIMATION(EFuelState)`) |
| `AAICharacterBase` → `AIHumanBase_BP_C` | native → BP | The customer. `OnFinishedTask(TaskClass, RenownReason, TaskResult, TotalMoney, Instigator)` → BP `Task Result` **pays the player** and updates stats and popularity (see `customers.md`) |
| `AGSSPlayerState` → `GSSPlayerState_BP_C` | native → BP | **The wallet.** `AddMoney(DetailedYieldType, Quantity, money, bTrackEconomy, MoneyType, ForcedYieldType)`, `SubtractMoney`, `GetMoney`. Reached through `GSSFunctionLibrary:GetGSSPlayerState(WorldContext)`, which takes no player index |
| `AGSSGameState` → `GSSGameState_BP_AiManger_C` | native → BP | Station-wide stats: `AddFuelMoney` (fuel profit), `UpdateHappyAngry` (popularity), minigame records |
| `AFuelPriceBoard` → `FuelPriceBoard_BP_C` (`/Game/Blueprints/TrafficSystem/`) | native → BP | The price sign, plus a price-setting minigame (`FromWorld` / `FromPC`). It can open or close all stations |
| `UTrafficManagerSubsystem` | native | **Holds the sell prices**: `FuelSellPrices`, `SetFuelSellPrice`, `OnFuelPriceUpdated`. The price feeds into traffic (`GetCurrentFuelPriceTrafficImpact`) |
| `UDA_FuelData` (via `AGSSWorldSettings.VehiclesFuelData`) | data asset | Per fuel type: min, max and default sell price, and the buy-price curve |
| `UPC_FuelOrder` | native widget | The PC tab for ordering fuel (100 / 200 / 500 buttons, today's cost) |
| `UAddGasStationFuelGameAction` | native GameAction | `FuelToAdd`. Probably how a delivery or upgrade adds fuel to the tank *(hypothesis)* |
| `FuelMagazine_C`, `FuelWheel_C`, `GoToFuelMagazine_C` (`.../FuelStation/`, `/Game/Blueprints/AI/Humans/Task/`) | BP | The station tank building and its valve wheel, plus the AI task that pours delivered fuel into it *(hypothesis)* |
| `Delivery_NBM_Gasoline_v3_C`, `OilTruck_BP_C`, `00_Vehicle_C:IsFuelDeliveryTruck` | BP | The fuel delivery driver and truck |
| `UTakeFuel_C` (`/Game/Blueprints/AI/Humans/Task/TakeFuel`) | BP AI task | The customer's "wait at the pump" task, including the queue. Finished by `FinishFuelMiniGame`; `LeaveFuelStation` ends it (see `customers.md`) |
| `UEmployee_Fuel_C` (`/Game/Blueprints/AI/Humans/Employees/Employee_Fuel`) | BP `UEmployeeTask` | The fuel attendant employee |
| `AJerryCan` → `PickUpItem_JerryCan_C` | native → BP | A portable can. It is filled at the pump (`FuelStation_Bp_C.JerryCan`, `PutJerryCan`) |
| `UFuelCarsObjective`, `UReachFuelCapacityObjective`, `URefuelJerryCanObjective`, `UStatKeeper`, `QuestChallengeManager` | native | Quest objectives and stats. A fill calls `StatKeeper:AddValue` and `QuestChallengeManager:StatUpdated` |
| `UEconomyTracker` (`FuelManaged`, `FuelSold`, `FuelBought`) | native | Economy stats. `FuelSold` is not called as a UFunction during a fill; maybe from inside `AddMoney` when `bTrackEconomy` *(hypothesis)* |
| Out of scope (DLC): `ABoatFuelDeliveryWheel`, `AFuelPistolMagazineBase.UsePistol`, `UWaterVehicleFuelMiniGame`, `UAirportFuelMinigameWidget`, the `AFuelStation` water and airport user setters | native | Boat and airport fuelling. These follow the same pattern and get handled later |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AFuelPistolBase.PistolUser` (BP also has `FuelPistol_C.User`) | `APawn*` | Who holds this pump's nozzle | `PistolUse` / `PutDownPistol` (also automatic at the end of a fill) |
| `FuelStation_Bp_C.PistolInUse` | bool | The nozzle is out of its holster | `OnPistolUserchanged(bool)` |
| `AFuelPistolBase.CurrentylUsedFuelEnter` (sic), `FuelPistol_C.Fuel Enter` | `AFuelEnter*` | Which car's fuel cap the nozzle is in | `PistolUse(Target, Instigator, FuelEnter)` from `OpenFuelEnter` *(hypothesis: set there)* |
| `AInteractableActor.GetCurrentUser()` / `GetCurrentEmployee()` | getter | The game's own "who is using this pump" | derived from the fields above *(hypothesis)* |
| `AFuelStation.FuelType` | `EFuelMagazine` (`GAS_STATION`, `AIRPORT`) | Which tank this pump draws from | placement |
| `AFuelStation.CurrentFuelSpeed`, `bIsHoldingSpace`, `SuccessTolerance` | float, bool, float | Flow rate (`CalcFuelSpeed`), space-held boost, how close counts as a hit | during the minigame |
| `AFuelStation.CurrentMoney` | float | Never touched by a traced function. Perhaps the price of the current fill, computed natively in `FinishFuelMiniGame` *(hypothesis)* | ? |
| `FuelMiniGame_C.CurrentFuel`, `TargetFuel`, `FuelMultiply`, `IsFueling`, `FinishedMinigame`, `TimeSinceStart`, `AICharacter`, `FuelStation`, `FuelPistol` | float, bool, refs | How much has been pumped, the customer's target, turbo multiplier, minigame state and the actors involved. **Local widget state on the fuelling machine only** | per tick while fuelling |
| `AAICharacterBase.FuelAmount` | float | Fuel the customer wants *(hypothesis: the source of `TargetFuel`)* | customer spawn (host RNG) |
| `UInventoryComponent.CurrentFuelCapacity` / `MaxFuelCapacity` / `FuelState` | float, float, `EFuelState` (`IsOk`, `NoOk`, `NoFuel`) | **Station tank level.** It probably lives on `AGSSGameState.ProductsInventory` *(hypothesis)*. `WBP_FuelBeforeTanking_C.CurInventory` points at it | `AddFuel`, `GetAndRemoveFuelFromInventoryInDeltaTime` |
| `AGSSPlayerState` wallet, probably `ItemInventory.money` (`UInventoryComponent.money`, `OnMoneyStatuedUpdated`) *(hypothesis)* | float | **The money a fill earns ends here** | `AddMoney` in `AIHumanBase_BP_C:Task Result`; also register sales (`2026-12-01_register-checkout.log` shows `AddMoney` + `AddCashMoney`) |
| `AGSSGameState.FuelEarnedMoney`, `FuelSpendMoney` (`AddFuelMoney`) | float | Fuel profit and loss stats | `AddFuelMoney` right after `AddMoney` in `Task Result`; order |
| `AGSSGameState` popularity (happy/angry) | ? | Station renown | `UpdateHappyAngry(Count, Instigator, SourceOfRenown, HappyReason)` in `Task Result` |
| `AGSSGameState.AirportFuel` | float | Airport tank (DLC) | airport fuelling, orders |
| `UTrafficManagerSubsystem.FuelSellPrices` | `TArray<FFuelSellPriceData{FuelType, FuelSellPrice}>` | **Price per unit** charged to customers | `SetFuelSellPrice` |
| `AFuelPriceBoard.CurrentDisplayPrice`, save `FuelBoardDisplayPrice` | float | The price shown on the sign | price change |
| save `FuelToDelivery` / `AirportFuelToDelivery` | float | Fuel ordered but not yet delivered | `UPC_FuelOrder:TryOrderFuel`, delivery arrival |
| `UPC_FuelOrder.AmountToOrder`, `TodayCost`, `MagazineType` | float, float, enum | The order being prepared in the PC UI | UI clicks (local) |
| `AGSSGameState.FuelStrike`, `FuelLast`, `NumberOfFuelRecords`, `MinFuelRecordVal`, `FuelingTuTDone` | int, float, bool | Minigame streak and records, tutorial flag | end of minigame *(hypothesis: no traced setter)* |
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

### Full fill-up with payment

From `2026-12-01_fuel-up-with-payment.log` (level-2 save). `Customer_NBM_FE_14_C` (task `TakeFuel_C_2147477316`) waits at `FuelStation_Bp_2` with a `NewCar_04_BP_C`. A second customer (`TakeFuel_C_2147476523`) waits in the queue and polls `TakeFuel_C:CheckIfCanMoveLine` once a second. One player does the whole fill.

1. (0.867) Nozzle pickup, identical to Trace 1 step 3: `FuelStation_Bp_C:SimpleInteraction` → `FuelPistol_C:PistolUse` → `SetHandleActor`, `OnPistolUserchanged`, HUD, `TaskBase:StartAssistant` on the customer's `TakeFuel_C`. The hose-range tick (`ShowFuelEnter`, `IsNotInStationRange`) is muted at 0.917.
2. (2.450) Click on the fuel cap: `Action_LPM_Pressed` → `ForceTraceLine` → `Product:GetAllowInteraction` (N) → `FuelEnter_00_C:SimpleInteraction` (S) → `VehiclePart:GetOwnerVehicle` (N), `AICharacterBase:GetAICharacterState` (N, on the customer; a "customer is waiting" check *(hypothesis)*) → `FuelEnter_00_C:OpenFuelEnter` (S). Inside `OpenFuelEnter`:
   - The minigame widgets are created: `FuelMiniGame_Score_C`, `FUEL_AIR_CLOCK_C`, `WBP_FuelStatus_C`, `Fuel_Place_Holder_C`, then `FuelMiniGame_C:Construct`. **`FuelMiniGame_C:Construct` calls `FuelPistol_C:StartMiniGame` (S) → `GSSPlayerCharacter:SetCharacterState` (N)**, then `FUEL_AIR_CLOCK_C:Set_Goal_Value` (the target mark).
   - `FuelPistol_C:PistolUse` (S, now aimed at the fuel cap) → `AddPistolOffsetWhenConnected` → `GSSCharacterBase:SetHandleActor` (N). The nozzle leaves the hand and sits in the car *(hypothesis: handle actor cleared)*. The pre-tank HUD (`WBP_FuelBeforeTanking_C`, tutorial) is destroyed.
   - Then `FuelEnter_00_C:DisableInteractionInfo`.
   - No `AFuelStation` or customer function runs at the start; the minigame start exists only on the fuelling machine.
3. (2.450 →, every frame, muted at 2.500) The drain: `FuelStation:GetAndRemoveFuelFromInventoryInDeltaTime` (N, on `FuelStation_Bp_2`) → `FuelMiniGame_C:OnFuelUpdate(CurrentFuelAmount)`, `Fuel_Place_Holder_C:OnFuelChanged`; then `Fuel_Place_Holder_C:UpdateFuelMinigame`, `FUEL_AIR_CLOCK_C:SetPointer`.
   - The caller is baseline-muted. It updates this widget's children, so it is almost certainly `FuelMiniGame_C:Tick` *(hypothesis)*. **The tank drain is driven by a UI widget's tick on the fuelling player's machine.**
   - `OnFuelUpdate` has the signature of `UInventoryComponent.OnFuelUpdated`, so the drain probably broadcasts an inventory's fuel delegate that the widget is bound to *(hypothesis: the station tank or the car's inventory)*.
   - The mute hides when the drain stops and what multiplier it gets. `CalcFuelSpeed` never shows (baseline-muted or called natively).
4. (3.667-5.517) Turbo, four bursts (3.667-4.584, 4.600-4.667, 4.717-4.884, 5.200-5.517): `FuelMiniGame_C:SPACE` → `TurboSpeed(true)` → `FUEL_AIR_CLOCK_C:StartEffectUI`; release `StopTurbo` → `TurboSpeed(false)` → `EffectToNormal`. All widget BP, no native call. The boost presumably reaches the station only as the drain's `AdditionalMultiplier` *(hypothesis)*.
   - `FuelMiniGame_C:CustomEvent_1` fires at 4.700, then every frame from 4.917 (muted at 4.967); perhaps the widget's `Timer` *(hypothesis)*. An achievement pop-up at 4.783 has no fuel caller.
5. (6.901, one frame) **Finish and payment.** The player clicks: `FuelMiniGame_C:StopFuelingLPM` (S) → `StopFuel` (S) → **`FuelStation:FinishFuelMiniGame(SpentFuel, TargetFuel)` (N)**, which calls:
   - `FuelStation_Bp_C:OnExtraMoney(ExtraMoney)` (S, BP event fired from native) → `MAIN_NOTIFICATION_C:Construct`. A bonus pop-up, maybe for a precise fill *(hypothesis)*.
   - `QuestChallengeManager:StatUpdated` (N).
   - **`AIHumanBase_BP_C:OnFinishedTask(TaskClass, RenownReason, TaskResult, TotalMoney, Instigator)` (S, on the customer) → `Task Result` (S)**, which pays out:
     - `GSSFunctionLibrary:GetGSSPlayerState` → **`GSSPlayerState:AddMoney` (N, `GSSPlayerState_BP_C`)** → `Money_Widget_WBP_C:MoneyUpdate`, `QuestChallengeManager:StatUpdated`.
     - `VIPSubsystem:GetCurrentMapDLC` / `IsVIPBonusActive` (×2) → `NPC_MONEY_WIDGET_C` (the floating "+$" over the customer).
     - **`GSSGameState:AddFuelMoney` (N)**, `GSSFunctionLibrary:GetStatKeeper` → `StatKeeper:AddValue` (N).
     - **`GSSGameState:UpdateHappyAngry` (N)** → `Happy_Widget_C`, `TestScalingWidget_C:UpdateHappy` ×3 (popularity goes up).
   - `TakeFuel_C:FinishBeginTask` (S) → `TaskBase:FinishBeginTask` (N), `ClearQueueTimer`, `RemoveNotification` (→ `GSS_Notification_Manager:CreateNotification`), then the customer's thank-you dialog (`WBP_3D_Dialog_C:PlayDialogue`) and happy animation.
6. (6.901, same frame, still inside `StopFuel`)
   - `FuelMiniGame_C:FuelFinished_AchievementEvent(TargetDifference)` → `AchievementManager:NativeHandleAchievement` ×2.
   - `FuelPistol_C:StopMiniGame` (S) → `SetCharacterState` → `FuelPistol_C:PistolUse` → **`PutDownPistol`** → `SetHandleActor`, `OnPistolUserchanged` → `PistolUserChanged`; `TaskBase:StopAssistant` on `TakeFuel_C`. **The nozzle returns to the pump by itself.**
   - `FuelMiniGame_C:Destruct` and the other widgets; `GSS_PlayerOverlay:ShowTabHolder`; `FuelEnter_00_C:OpenFuelEnter` again (closes the cap *(hypothesis)*).
7. **No cash desk.** Payment is complete at 6.901. In the remaining 14 s there is no register call, no `AddCashMoney`, no `GetMoneyFromJoe`, and no traced function touches `AFuelStation.CurrentMoney`.
8. (7.117) The customer leaves the pump: `NPC_NBM_Female_AnimBp_C:EndHappyActionAnim` → `TakeFuel_C:LeaveFuelStation` (S) → `TaskBase:FinishEndTask` (N). Inside that call:
   - The queued customer's `TakeFuel_C:StartTask` → `InQueueOrCanBeAdded`, `InteractableActor:AddToQueue` (N), `UpdateCarPath`, `MoveInQueue`. The line moves up.
   - A new `GoToHome_C:InitializeTask` / `StartTask`: the served customer's next task *(hypothesis: it was created by `LoadTaskIfNeeded` in `Task Result`)*.
   - (7.350) `AIHumanBase_BP_C:RotateToTarget` on the customer, `BTT_MoveToVehicle_C:OnSuccess`: she walks back to her car.
9. (8.900) `FuelPistol_C:LimpEvent` (the hose's `LimpTimerHandle`).
10. The trace ends at 20.7 s and **the served customer never despawns**. Four other customers are destroyed at `ExitPoint_BP` (3.35, 13.10, 16.48, 20.70), none of them `Customer_NBM_FE_14_C`. Car driving is not visible. At 19.900 `BTT_LeaveCar_C:ReceiveExecuteAI` → `PrintLeaveFuelLog` → `NewCar_06_BP_C:StopDriving` / `ExitVehicle`, probably the next queued car parking at the pump *(hypothesis)*.

Not seen: `UEconomyTracker:FuelSold`, `AddCashMoney`. `UGlobalEventSubsystem.OnCustomerCarFueled` is a delegate, so the tracer only shows it if a bound UFunction runs; none did.
Noise: `BackMask:AwardMoney` → `InventoryComponent:AddMoneyInventory` (5.567, 11.234) is trunk loot rolled for newly spawned cars, not payment.

### Changing the fuel price (board, world mode)

From `2026-12-01_fuel-price-change_board.log`. A player edits the price on `FuelPriceBoard_BP_2` and accepts the popup. A customer was queued at `FuelStation_Bp_2`.

1. (0.967) `Action_LPM_Pressed` → `ForceTraceLine` → `FuelPriceBoard_BP_C:CanBeInteractable` → `FuelPriceBoard:IsInteractable` (N) → `FuelPriceBoard_BP_C:SimpleInteraction` → `Item:SimpleInteraction`. Then `OnSetMinigameActive`, `SetCloseStationVisiblity`, `K2_OnEndViewTarget` (the camera moves to the board), and reads of `DA_FuelData:GetDefaultFuelPrice` / `GSSGameState:GetFuelSellPrice`.
2. (2.417) Editing the digits reads `DA_FuelData:GetMinFuelPrice` / `GetMaxFuelPrice` (clamping). **Nothing is applied while editing**: it's all local UI.
3. (3.717) `FuelPriceBoard_BP_C:ShowConfirmationPopup` (S) → `TrafficManagerSubsystem:GetFuelSellPrice`.
4. (4.750) Accept: `FuelPriceBoard_BP_C:OnPopupExitEvent(bAccepted)` (S), then, all in one frame:
   - `FuelPriceBoard:OpenCloseAllFuelStations` (N), first call (presumably `bOpen=false`). **Every customer queued for fuel is sent home**: `AIHumanBase_BP_C:GoToHome` → `AICharacterBase:GoToHome` → `TakeFuel_C:FinishBeginTask` / `ClearQueueTimer` / `RemoveNotification` / `QuitQueue`, then `GoToHome_C:InitializeTask` / `StartTask`. The queue reshuffles while this happens (`InteractableActor:AddToQueue`, `TakeFuel_C:MoveInQueue`).
   - `FuelPriceBoard:OpenCloseAllFuelStations` (N), second call (presumably `bOpen=true`). No AI calls.
   - `TrafficManagerSubsystem:SetFuelSellPrice(FuelType, NewPrice, BroadcastUpdate, ActionInstigator)` (N). It clamps against `DA_FuelData` min/max/default, then fans out to `AISpawnPoint:OnTrafficImpactUpdated(int)` on every spawn point → `TrafficSettings:GetSpawnTimeByTrafficImpact`. **The price takes effect immediately** and changes customer spawn timing right away (not on the next hour).
   - `FuelPriceBoard:OnPopupExit(bAccepted, bCloseMinigame)` (N).
5. (6.467) Leaving the board: `FuelPriceBoard:CancelMinigame` → `K2_OnBecomeViewTarget` → `OnSetMinigameActive` → `SetCloseStationVisiblity` → `FuelPriceBoard:SetupInteractionType`.

The PC mode (`FromPC`) is not traced yet.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `FuelPistol_C:PistolUse` (S) | pre | **Client:** block and send `PumpUseRequest` (pick-up) or `PumpRelease` (when `PistolUser` is already us). **Host:** for a local player, take the lock first. Note it is also called inside `OpenFuelEnter` (nozzle into the car) and `StopMiniGame` (auto put-down); only block the pick-up from `FuelStation_Bp_C:SimpleInteraction` |
| `FuelStation_Bp_C:OnPistolUserchanged` (S) | post | **Host:** broadcast `PumpState` (user, in-use). Clients apply it to the remote pump: set `PistolUser` to the puppet and attach the nozzle to the puppet's hand |
| `FuelPistol_C:PutDownPistol` (S) | post | Release the lock. Runs by itself at the end of every fill. Also needed when a player disconnects while holding a nozzle (host-side force put-down) |
| `InteractableActor:GetCurrentUser` (N) | post | Fallback lock: return the remote puppet so that the game's own `CanBeInteractable` refuses the pump *(hypothesis: the BP checks it)* |
| `FuelEnter_00_C:SimpleInteraction` (S) | pre | Start of a fill. **Client:** send `FuelingStart(pump, car, target)`. Run the minigame locally (it is local by design) |
| `FuelPistol_C:StartMiniGame` / `StopMiniGame` (S) | post | Mark a pump "fuelling car X" / free. `StartMiniGame` is called from `FuelMiniGame_C:Construct`, `StopMiniGame` from `FuelMiniGame_C:StopFuel` |
| `AFuelStation:GetAndRemoveFuelFromInventoryInDeltaTime` (N) | pre | Runs every frame from the fuelling machine's widget. **Client:** let it run for the local gauge, then overwrite with the host's `TankLevel`. **Host:** for a remote fill, drain from `FuelingProgress` (or once at `FuelingFinished`) |
| `FuelMiniGame_C:StopFuel` (S) | pre | Single exit of the minigame (click via `StopFuelingLPM`; probably `ForceStopFuel` too). Read `CurrentFuel` / `TargetFuel` here for `FuelingFinished` |
| `AFuelStation:FinishFuelMiniGame(SpentFuel, TargetFuel)` (N) | pre | **The payment hook.** **Client:** block it, since it would pay into the client's own `GSSPlayerState` and finish a puppet customer's task. Send `FuelingFinished` and let the rest of `StopFuel` (achievement, `StopMiniGame`, put-down) run. **Host:** call it on its own pump with the client's numbers *(open: does it need a live widget or nozzle-in-car to find the customer?)* |
| `AIHumanBase_BP_C:OnFinishedTask` (S) | post | **Host:** the customer's task result and money meet here. Basis for `customers.md`'s task-done sync |
| `AGSSPlayerState:AddMoney` / `SubtractMoney` (N) | post | **Host:** broadcast the wallet (future money doc). **Client:** game logic must not change it; apply host totals. Also used by register sales |
| `AGSSGameState:AddFuelMoney`, `UpdateHappyAngry` (N) | post | **Host:** stats and popularity, sent with the money / popularity sync |
| `UInventoryComponent:AddFuel` / `OnFuelUpdated` (N) | post | **Host:** broadcast `TankLevel` (throttled) |
| `FuelPriceBoard_BP_C:OnPopupExitEvent(bAccepted)` (S) | pre | **Client:** when `bAccepted`, block it and send `FuelPriceRequest`. Blocking here (not at `SetFuelSellPrice`) also stops the client's own `OpenCloseAllFuelStations` from sending its replica customers home |
| `UTrafficManagerSubsystem:SetFuelSellPrice` (N) | post | **Host:** broadcast `FuelPrice`. Clients apply it by calling `SetFuelSellPrice` directly (only the subsystem and spawn timers react; spawn timers are inert on clients anyway). Its `ActionInstigator` argument may identify the player |
| `FuelPriceBoard:OpenCloseAllFuelStations(bOpen)` (N) | pre | **Client:** suppress it (it drives customer AI). The host runs it as part of the accepted price change, and the customers leaving replicate as normal AI |
| `UPC_FuelOrder:TryOrderFuel` / `UGlobalEventSubsystem.OnFuelOrdered` | pre / post | **Client:** send `FuelOrderRequest`. **Host:** pay, spawn the truck, broadcast |
| `UAddGasStationFuelGameAction` (execution path unknown) | post | A possible single choke point for tank refills *(hypothesis)* |
| `UEmployee_Fuel_C:TickObject` / `RemoveFuelFromInventory` | pre | **Client:** suppress it, because employees run on the host only |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Pump lock (who holds which nozzle) | **host-arbitrated**, first request wins | Wait for `PumpUseGranted` before `PistolUse` runs. If denied, show "in use" |
| Nozzle visuals for remote users | owner's input, relayed by the host | Attach the nozzle and cable to the puppet; no gameplay |
| Minigame input (click, turbo, stop) | **client that holds the nozzle**. Confirmed: the whole minigame, including the drain tick, lives in `FuelMiniGame_C` on that machine | Run it locally and stream `FuelingProgress` |
| Fuel actually dispensed and money earned | **host** (validates `spent ≤ tank`, the right car, sanity limits), by running `FinishFuelMiniGame` | Send `FuelingFinished`; block local `FinishFuelMiniGame`. Apply `FuelingResult` |
| Player money (wallet) | **host-owned, one shared wallet**: the host's `GSSPlayerState`. `GetGSSPlayerState(WorldContext)` returns the local player, so on the host every payout lands there no matter who fuelled *(hypothesis)* | Never change it from game logic; apply host totals (future money doc) |
| Fuel stats and popularity (`AddFuelMoney`, `UpdateHappyAngry`, `StatKeeper`) | **host** (side effects of `Task Result`) | Display only |
| Station tank level | **host-owned** | Suppress local drains and refills; apply `TankLevel` |
| Customer finishing `TakeFuel`, leaving, the queue moving up | **host** (`FinishFuelMiniGame` → `TakeFuel_C:FinishBeginTask` → `LeaveFuelStation`) | Replicated AI (`customers.md`) |
| Fuel sell price | **host-owned** (any player may request it) | Send `FuelPriceRequest`; apply `FuelPrice`. Editing the digits on the board is local UI; only the accepted popup is sent |
| Queued fuel customers leaving on a price change | **host** (side effect of `OpenCloseAllFuelStations`) | Suppress locally; the customers leave via replicated AI |
| Buy price / daily curve (`GetFuelBuyPrice(Type, DayOffset)`) | host (depends on the synced day) | Read-only |
| Fuel order and delivery truck | **host** | Send `FuelOrderRequest`. The truck replicates as an AI vehicle (`customers.md`) |
| Customer target amount (`FuelAmount`, `TargetFuel`) | **host** (spawn RNG) | Receive it with the customer spawn |
| Fuel employee | **host** | Pump AI is suppressed; see the pump via `PumpState` (employee as user) |
| Achievements (`FuelFinished_AchievementEvent`) | the fuelling player's machine | Local, not synced |
| Minigame records (`FuelStrike` etc.) | host save *(open: per-player?)* | Display only |

## Sync design (draft)

### Implemented: pump lock (protocol 6, `game/shop/StationLocks`)

- Each side watches its registered pumps through the nozzle: `AFuelStation.Pistolet` (child actor component) → `ChildActor` (the `FuelPistol_C`) → `AFuelPistolBase.PistolUser`. Taking the nozzle claims the pump on the host (`LockClaim`); putting it back releases it. `FuelStation_Bp_C.PistolInUse` is no use for this: it stays false while a player holds the nozzle (first two-instance test).
- The host keeps the lock table (first claim wins) and broadcasts `LockState`. Tested with two instances: while one player holds a nozzle, the other can't take it from the same pump.
- `FuelStation_Bp_C:SimpleInteraction` (which leads to `FuelPistol_C:PistolUse`) is skipped (ADR 0002) for anyone else while the pump is held. The skip is logged once; there is no in-game message.
- A client showing the host's customers can fuel them (`game/shop/checkout/FuelClient`). Without a customer in the pump's queue the nozzle can't be picked up, because `SimpleInteraction` needs `GetCurrentUser`. So every 0.5 s the client takes the first host customer whose `TakeFuel_C` task aims at the pump, gives its replica a `TakeFuel_C` task and calls `AddToQueue`, points the replica's `AICharacterBase.Vehicle` at its replica car, and makes the replica own that car (`SetOwner`). `FuelStation_Bp_C:SimpleInteraction` only picks up the nozzle when `CanBeInteractable` passes and a cast of the current user's `Vehicle`, then one of the car's child actor components, then its `ChildActor`, to `FuelEnter` succeeds (read from its bytecode with `ScriptDump`). A replica that wasn't seated in its car on this machine has no `Vehicle`, so the click returned false. The car also needs its fuel cap: the game sets `AGSSWheeledVehicle.VehicleOptymalizeType` (0 default, 1 fuel, 2 repair, 3 car wash) on a deferred-spawned car, and its `BeginPlay` drops the parts that job doesn't need, the `FuelEnter` component among them. Calling `VehicleStartSetup(Fuel)` afterwards doesn't bring it back. So the host sends the car's setup in `CustomerSpawn` (protocol 21) and the client sets it on the replica car before `FinishSpawningActor`. Staging also calls `VehicleInteractMode(true)`, which the game calls when a driver gets out.
- Clicking the fuel cap (`FuelEnter_00_C:SimpleInteraction`) only calls `OpenFuelEnter` when the owner's `TakeFuel_C` task is current and `GetAICharacterState` returns `EAIState::Wait` (0); 1 shows "This car has been refueled." and 2 does nothing (read from its bytecode). A replica has no AI controller and reads 2, so the client returns 0 for staged replicas from a post hook on the native. The minigame's target comes from the customer's `FuelAmount`, which the host sends in `CustomerTask` (protocol 22) and the client copies onto the replica. `FuelEnter_00_C:SimpleInteraction` finds the customer through the car's owner. The replica is put back at the head of the queue every frame until the fill is reported.
- The replica's `TakeFuel_C` queue, movement and notification functions are blocked. `FinishFuelMiniGame` calls `OnFinishedTask` on the replica, whose `Task Result` is blocked and sent to the host as `CheckoutResult` (the same message as the register). The host checks the customer still has `TakeFuel_C` at that pump with nobody serving it, then calls `OnFinishedTask` with `FUEL_CUSTOMER_SERVED` and `FinishBeginTask`.
- **Not yet:** the fill's price comes from the client's pump and fuel price, and the client's own tank drains. The host doesn't drain its tank for a client's fill.

Pump ids: level pumps keep their object path on every machine (`FuelStation_Bp_2`, confirmed by the entity registry test). Built pumps need the shared entity-id scheme from `interaction.md`.

| Message | Dir | Channel | Fields |
|---|---|---|---|
| PumpUseRequest | C→H | reliable | `u32 pumpId`, `u8 playerId` |
| PumpUseGranted / PumpUseDenied | H→C | reliable | `u32 pumpId`, `u8 holderId` (deny reason = current holder) |
| PumpRelease | C→H | reliable | `u32 pumpId` |
| PumpState | H→all | reliable | `u32 pumpId`, `u8 holderId` (0xFF = none, 0xFE = employee), `u32 carId` (fuel cap in use, 0 = none) |
| FuelingStart | C→H, H→all | reliable | `u32 pumpId`, `u32 carId`, `f32 targetFuel` |
| FuelingProgress | owner→H→all | unreliable-sequenced, 10 Hz | `u32 pumpId`, `f32 currentFuel`, `u8 flags` (turbo) |
| FuelingFinished | C→H | reliable | `u32 pumpId`, `u32 carId`, `f32 spentFuel`, `f32 targetFuel`. Also frees the pump lock, because the client's nozzle puts itself down |
| FuelingResult | H→all | reliable | `u32 pumpId`, `u32 carId`, `f32 spentFuel`, `f32 moneyEarned`, `f32 extraMoney` (`OnExtraMoney`). Wallet, popularity and the customer's task go in their own messages |
| TankLevel | H→all | reliable, on change, throttled to 2 Hz | `u8 fuelType`, `f32 current`, `f32 max`, `u8 fuelState` |
| FuelPriceRequest | C→H | reliable | `u8 fuelType`, `f32 newPrice` |
| FuelPrice | H→all | reliable | `u8 fuelType`, `f32 sellPrice`, `f32 boardDisplayPrice` |
| FuelOrderRequest | C→H | reliable | `u8 fuelType`, `f32 amount` |
| FuelOrderResult | H→all | reliable | `u8 fuelType`, `f32 amount`, `f32 cost`, `f32 pendingDelivery`, `u8 ok` |
| JerryCanFuel | H→all | reliable | `u32 itemId`, `f32 fuel` |

Join-in-progress needs a snapshot: every `PumpState`, both `TankLevel`s, `FuelPrice`, and the pending deliveries.

## Open questions / next traces

- [x] **Trace: a full fill-up with payment.** Done (`2026-12-01_fuel-up-with-payment.log`). It confirms `FuelPistol_C:StartMiniGame` (from the widget's `Construct`), the per-frame drain (muted after 3 calls), `FinishFuelMiniGame` and the payout. Missing: the served customer driving off and despawning (trace ended first), and `OnCustomerCarFueled` (a delegate, invisible to the tracer).
- [x] Is payment immediate at `FinishFuelMiniGame`, or at the cash desk? **Immediate.** `FinishFuelMiniGame` → `AIHumanBase_BP_C:OnFinishedTask` → `Task Result` → `GSSPlayerState:AddMoney` + `GSSGameState:AddFuelMoney`, same frame. No register step follows.
- [ ] `FinishFuelMiniGame` arguments and the payout formula (`TotalMoney`, `ExtraMoney`, `RenownReason`, `AddMoney` yield/money type). Does a short or over-fill give `TaskFalse` or less money? Needs GSSTracer param logging.
- [ ] Can the host call `FinishFuelMiniGame(spent, target)` for a remote player's fill with no local widget or nozzle in the car? How does it find the customer (`CurrentylUsedFuelEnter` → vehicle → driver, or the task's `Assistant`)? Fallback: call `OnFinishedTask` on the customer directly.
- [ ] Does `GetGSSPlayerState(WorldContext)` always return player 0's state? Where is the wallet stored (`ItemInventory.money`?) Read it with CoopProbe. This belongs in a money doc shared with the register.
- [ ] Which inventory does the drain change, and is `FuelMiniGame_C:OnFuelUpdate` bound to the station tank's `OnFuelUpdated` or the car's? Trace with the drain unmuted, or probe `CurrentFuelCapacity` before and after.
- [ ] Is the drain caller really `FuelMiniGame_C:Tick`? Re-trace with the baseline mute off for that widget.
- [ ] What is `OnExtraMoney` (precision bonus?), and what is `FuelMiniGame_C:CustomEvent_1`?
- [ ] When does `ForceStopFuel` fire (tank empty, customer leaves, player walks away)? Does it also reach `FinishFuelMiniGame`?
- [ ] Is `UEconomyTracker:FuelSold` called inside `AddMoney` (`bTrackEconomy`)?
- [ ] **Trace: the served customer leaving.** Record from `LeaveFuelStation` until the car despawns at an exit, for `customers.md`.
- [ ] **Trace: ordering fuel on the PC.** `UPC_FuelOrder` → truck spawn (`OilTruck_BP`?) → `GoToFuelMagazine_C` → `FuelWheel_C` interaction → `AddFuel` / `UAddGasStationFuelGameAction`. Does the player have to turn the wheel?
- [x] **Trace: changing the price (world mode).** The price applies immediately at the accepted popup, via `SetFuelSellPrice`, and resets spawn timing. Accepting also closes and reopens all pumps, which sends queued fuel customers home. See Flow.
- [ ] Price change from the PC (`FromPC` mode): same `OnPopupExitEvent` path?
- [ ] `SetFuelSellPrice` / `OpenCloseAllFuelStations` parameter values (`ActionInstigator`, the `bOpen` order). Needs GSSTracer param logging.
- [ ] Does a price change send queued customers home even when the price went *down*? Is that intended game behaviour or a side effect of the close/reopen?
- [ ] Which `UInventoryComponent` is the station tank? Read `CurInventory` at runtime with CoopProbe.
- [ ] Does `GetCurrentUser` read `PistolUser`? If so, setting it to a puppet gives a free lock.
- [ ] Is `FuelStation_Bp_N` naming stable across machines with the same save? Do built pumps spawn at runtime?
- [ ] Trace a jerry-can fill and the fuel employee (`Employee_Fuel_C`), including `OnNotEnoughFuelForTask` when the tank is empty.
- [ ] Are minigame records (`FuelStrike`, `NumberOfFuelRecords`) per player or per station save?

## Sources

- Trace: `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (lines ~646-1026 and the summary)
- Trace: `research/traces/2026-12-01_fuel-price-change_board.log` (price change, 0.97-6.5 s)
- Trace: `research/traces/2026-12-01_fuel-up-with-payment.log` (level-2 save; full fill with payment, 0.87-20.7 s; payout at 6.901, lines ~249-321)
- Trace: `research/traces/2026-12-01_register-checkout.log` (summary only, for `AddMoney` + `AddCashMoney` at the register)
- Headers (`research/dumps/build-22000268/CXXHeaderDump/`):
  - `GSS2.hpp`: `AFuelStation`, `AFuelPistolBase`, `AFuelEnter`, `AFuelPriceBoard`, `AInteractableActor`, `AJerryCan`, `AGSSGameState`, `AGSSPlayerState`, `AAICharacterBase`, `UTaskBase`, `UInventoryComponent`, `UTrafficManagerSubsystem`, `UDA_FuelData`, `UPC_FuelOrder`, `UAddGasStationFuelGameAction`, `UGlobalEventSubsystem`, `UEconomyTracker`, objectives, `FGameStateSave`
  - `GSS2_enums.hpp`: `EFuelMagazine`, `EFuelState`, `EEmployeeTask`, `EPriceBoardInteractionType`, `EMoneyType`, `EEconomyDetailedYieldType`, `ETaskResult`, `ERenown_Reasons`
  - BP headers: `FuelStation_Bp.hpp`, `FuelPistol.hpp`, `FuelEnter_00.hpp`, `FuelMiniGame.hpp`, `WBP_FuelBeforeTanking.hpp`, `WBP_FuelStatus.hpp`, `FuelPriceBoard_BP.hpp`, `FuelMagazine.hpp`, `FuelWheel.hpp`, `GoToFuelMagazine.hpp`, `TakeFuel.hpp`, `Employee_Fuel.hpp`, `AIHumanBase_BP.hpp`
- Asset paths: `UE4SS_ObjectDump.txt`
