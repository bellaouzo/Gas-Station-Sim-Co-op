# Product orders & delivery

> **Status:** syncing (shared wallet and warehouse; the host's products truck is shared: cargo, doors, parking and a host-arbitrated pallet; a client's own order goes through the host's pending order, with a warehouse fallback; the host-side spawn probe and pallet edge cases are still pending).
> **Sources:** `research/traces/2026-12-01_pc-order-and-delivery.log` (level 2 save, 0.3-144.6 s), `research/traces/2026-12-02_products-order-truck-spawn-second-order.log` (day 9 save, order 48.7 s, truck spawn 50.8 s, refused second order 71.7 s), dump build `research/dumps/build-22000268-full` (headers, bytecode).
> **Needed by:** "Delivery truck arrival and unloading".

## Summary

Covers ordering shop products on the office PC (Delivery tab), paying for them, the delivery truck that brings them, and unloading the truck into the warehouse.
In co-op, an order must be paid once from the shared money, one truck must arrive for everyone, and the goods must land once in the shared warehouse.
Key findings:
- **The whole order is one pallet.** Goods never exist as product actors. They move between `UInventoryComponent`s with `ExportInventoryItems`: pending order (`AGSSGameState.ProductsInventory`), then the truck (`AGSSWheeledVehicle.ItemInventory`), the carried pallet (`LiftBox_C`), and the warehouse (the local player's `ItemInventory`).
- **There is no delivery countdown.** The truck spawned 2.7 s after the order and drove in for about 83 s. The PC "delivery status" is derived from the live AI truck, not from a stored ETA.
- **The order call doesn't spawn the truck.** `TryOrderProducts` pays and leaves the goods pending; the next ordinary `AIManager_BP_C:TrySpawnVehicle` tick spawns `ProductsTruck_BP_C` and loads it from `ProductsInventory` (2026-12-02 trace). Pending stock alone brings no truck (probe 1, 2026-12-04 client test); the truck class must also be in `AIManager.ComingVehicles`, the spawn queue *(hypothesis from bytecode)*, which the mod now fills for a client's order.
- **One products delivery at a time.** A second order while the truck is on the road is refused with an on-screen alert; nothing is charged and the basket stays. Fuel orders have their own delivery and don't block it.
- **Money and warehouse are per player in the game** (`AGSSPlayerState.ItemInventory`). The payment happens inside native `PC_OrderList:TryOrderProducts`. The mod already shares both (`MoneyShare`, `WarehouseShare`), so each player orders from their own PC and the goods reach everyone.

The first trace covers the whole flow: one order, the truck arrives, both doors opened, the pallet carried into the warehouse, the driver leaves (99.1 s). The second covers the spawn tick and a refused second order. Fuel ordering (`UPC_FuelOrder`) is in `fuel.md`; the tanker as a vehicle is in `vehicles.md`.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AComputer` / `Computer_C` (`/Game/Blueprints/Buildings/Computer`) | native / BP | The office PC. `SimpleInteraction` opens `WBP_MainPC_C` |
| `UMainPC` / `WBP_MainPC_C` (`/Game/NewUI/PC/`) | native / BP widget | PC shell: `ChangeTab`, `ChangeTabByCard`, `GetCurrentTab` |
| `PC_Delivery_C : PC_Selectable_Base_Tab_C` (`/Game/NewUI/PC/PcTabs/`) | BP widget | The Delivery card/tab. Opens the supply screen |
| `PC_Supply_Base_WBP_C` (instance `PC_Supply_Products_WBP_C`), `PC_SupplyBox_C`, `PC_SupplySlot_C`, `PC_Product_ItemSlot_C : PC_ItemSlotBase_C` (`/Game/NewUI/PC/PcInnerTabs/`) | BP widgets | The catalogue: category boxes (gated by `CheckBuidlingHasProperlevel`), product slots with price and stock (`SetStockAmmount`), the buy button (`OnAddToCart`) |
| `UPC_OrderList` / `PC_OrderList_WBP_C` | native / BP widget | **The basket and the commit.** `OrderBasket` (`TArray<FBasketItemStruct>`), `OrderCards`, `DeliveryCost`, `DeliveryTreshold`, `VehicleToSpawn`. `AddToShoppingBasket`, `GetBasketCost(bool& WasFeeAdded)`, `GetBasketCapacity`, **`TryOrderProducts`**, `OrderProducts(Vehicle, PlayerState, Player)`, `BuyCards`, presets. Refusals go through `GSSBaseWidget:ShowMessageOnScreen` (`AllertMessage_C`) |
| `UPC_OrderList_Position` / `PC_OrderList_Position_WBP_C` | native / BP widget | One basket line (`UpdatePosition`, `SetStockAmount`, `GameplayHelper:GetAmountOfItemOnShelf`) |
| `UPC_OrderPreset` / `PC_OrderPreset_WBP_C` | native / BP widget | Saved basket presets (`GSS_NewHud:GetOrderPresets`, save `FGameStateSave.ProductsPreset`) |
| `UPC_DeliveryStatus` / `WBP_ShopOrder_Animation_C` (`/Game/UI/`) | native / BP widget | The "truck on the road" animation. `CheckForDeliveryStatus(FTimeStruct)`, `GSSGameState_BP_C:DeliveryStatus`, `StartDeliveryAnimation(IsDeliveryOnTheRoad, bRoadBack)` |
| `AGSSGameState` / `GSSGameState_BP_C` / `GSSGameState_BP_AiManger_C` | native / BP | `ProductsInventory` (**pending order stock**), `MainPlayerOrderM` (`FAllPlayerOrders`), `AddBoughtActor`, `GetProductBuyPrice(Curve, DayOffset)`, `GetProductCurrentPriceToAverageRatio`. BP: `DeliveryStatus(VehicleClass, bDelivery, TaskClass)`, `Delivery Status Old`, `GameManagerLibrary:GetAIManager` |
| `AGSSPlayerState` / `GSSPlayerState_BP_C` | native / BP | **Money and warehouse**, both in its `ItemInventory` (`money.md`, `shop.md`). `GetMoney`, `HasEnoughMoney`, `SubtractMoney`, `AddMoney`, delegate `OnCharacterMoneyDelegate` |
| `UAIManager` / `AIManager_BP_C` (component on the game state) | native / BP | **`TrySpawnVehicle` spawns the truck** on its normal tick. `SetupDeliveryCars(Character, Vehicle)` gives the driver its task and loads the truck. `SpawnAICharacterSynchronously`, `GetCharacterRequiredByVehicle` exist but never showed in a trace. Fields `ComingVehicles`, `DeliveryCharactersToSpawn`, `NBM_DeliveryCharactersToSpawn`, `DeliveryBox` |
| `ProductsTruck_BP_C : 00_Vehicle_C` (`/Game/Blueprints/Vehicles/`) | BP vehicle | The delivery truck. Child actors `SupBox`, `TruckDoor_L_BP`, `TruckDoor_R_BP`. `LoadInventoryTruck(Target)`, `Old Load Inventory Truck`, `SetTruckDoorsOpen(bool)`, `VehicleInteractMode(bool)`, `IsProductsDeliveryTruck` (`vehicles.md`) |
| `TruckDoor_L_BP_C`, `TruckDoor_R_BP_C` (`.../VehicleParts/`) | BP `AVehiclePart` | Rear doors. `SimpleInteraction` then `OpenDoorR` (timeline), `bOpen` |
| `ASupBox : AItemBox` / `SupBox_BP_C` (`/Game/Blueprints/Items/`) | native / BP | The crate shown in the truck. `TruckInventory` (set by `ChangeInventory` to the truck's `ItemInventory`), `bCanBePickedUp`, `UpdateItemBox`. `SimpleInteraction` spawns the pallet |
| `AItemBox` / `LiftBox_C` (`/Game/Blueprints/Items/LiftBox`) | native / BP | **The carried pallet.** `InventoryComponent`, `OtherInventory`, `Shelf`, `CanPlace`, `Markers`, `IsAirplane`, `LiftBoxShelvFind`. LMB drops it into storage; it also has an RMB event and save hooks |
| `MagazineShelf_C` (`/Game/Blueprints/Buildings/`) | BP | Warehouse rack visuals (`Inventory`, `RefreshShelvs`), same as `shop.md` |
| `GoToMagazine_C : UIteractableActorTask` (`/Game/Blueprints/AI/Humans/Task/`) | BP AI task | The driver's task. Waits until the truck's `ItemInventory` is empty, then `CloseVehicleDoors` and finishes |
| `DeliveryMarker_BP_C : AObjectiveMarker`, `ObjectiveMarker_BP_C` (`/Game/Blueprints/Events/`) | BP | HUD markers for the truck and the pallet's drop target (`GSSFunctionLibrary:CreateObjectiveMarker`) |
| `OpenMagazine_C : AInteractableBuilding` | BP | The warehouse door lever. Used after the unload (103.3 s). It toggles `GSSGameState.bMagazineEnabled`, which opens the big doors; the truck only drives in when the host's are open. Shared by `ToggleShare` (`world.md`, "Doors, levers and switches") |
| `UEconomyTracker` (`ProductBought`, `AddNewDailyEconomyInfoOrder`), `UQuestChallengeManager:StatUpdated` | native | Economy and quest stats. `StatUpdated` fires on the order |
| Same pattern, not traced: `UPC_FuelOrder` (`fuel.md`), `UPC_GarbageDeliveryTab`, car-parts and ice-cream orders (`EOrdersType`), airport storage (`IsAirplane`) | native / BP | Other PC orders using the same delivery-vehicle mechanism (`AIManager_BP_C:SetupDeliveryCars` branches on every truck type) |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `UPC_OrderList.OrderBasket` (+ `OrderCards`) | `TArray<FBasketItemStruct{ItemToAdd, Quantity, RestockAmount, Price, DataTableItemName, ...}>` | The basket being built. **Local UI.** `Price` is cached in the basket | `AddToShoppingBasket`, position edits, presets |
| `UPC_OrderList.DeliveryCost`, `DeliveryTreshold` | int32 | Delivery fee, and the basket value above which it is free *(hypothesis)* | data |
| `AGSSPlayerState.ItemInventory.money` | float | **Money.** Per player in the game; one shared wallet in co-op (`MoneyShare`) | `SubtractMoney` inside `TryOrderProducts` *(hypothesis)* |
| `AGSSGameState.ProductsInventory` / save `FGameStateSave.ProductsInventory` | `UInventoryComponent` / `TArray<FSlotStruct>` | **Ordered goods not yet delivered.** Saved, so an order survives a reload. Pending tanker fuel sits here too (`vehicles.md`) | Filled natively by the order, no UFunction (probe 2 first saw it 1.15 s later); exported into the truck by `Old Load Inventory Truck` when the spawn tick creates the truck |
| `AGSSGameState.MainPlayerOrderM` (`FAllPlayerOrders`), save `PreviousOrderProducts` | struct | Order history ("previous order"), per `EOrdersType` | order commit *(hypothesis)* |
| `AGSSGameState` bought-actor stats | n/a | `AddBoughtActor(Class, Amount)` | order commit (1 call for 1 basket line) |
| `UAIManager.ComingVehicles` | `TArray<TSubclassOf<AGSSWheeledVehicle>>` | **Special vehicles queued to spawn** *(hypothesis, strongly supported)*: `Event_Bus_C:SpawnBus` loads the bus class and `Array_Add`s it here to call the bus, and `ProductsTruck_BP_C` / `OilTruck_BP_C` add their own class back when destroyed with cargo left. `Delivery Status Old` finds the delivery class here (`Array_Find`) before it looks for a live truck. Probe 2 saw no change because the entry came and went within the 1.15 s (guessed). The mod queues the products truck here for a client's order | order (native, after the truck class loads; guessed), bus event, truck `ReceiveDestroyed`; the spawn tick takes it out |
| `UAIManager.VehiclesToSpawn` | `TArray<TSoftClassPtr<AGSSWheeledVehicle>>` | No Blueprint reads or writes it. Next to `VehiclesBannedFromGarage` / `...CarWash` / `VIPVehicles` it looks like the customer car pool, not a queue *(hypothesis)*; the mod doesn't touch it | data |
| `UPC_OrderList.VehicleToSpawn`, `UPC_FuelOrder.VehicleToSpawn` | `FName` | Row of `/Game/DataTable/DT_TruckDelivery` (`FTruckDelivery`: `Vehicle` soft class, `MarkerWidgetClass`), the table `GSSWorldSettings.DTDeliveryTrucks` that `DeliveryMarker_BP_C:Find Delivery Marker Class` also reads *(hypothesis: row values not dumped)* | data |
| `AGSSWheeledVehicle.ItemInventory` on `ProductsTruck_BP_C`, mirrored by `SupBox_BP_C.TruckInventory` | `UInventoryComponent*` | **Truck cargo.** `Old Load Inventory Truck` exports into the truck's `ItemInventory` and hands it to the crate with `ChangeInventory` | `LoadInventoryTruck` at spawn; emptied when the pallet is taken |
| `TruckDoor_*_BP_C.bOpen` | bool | Rear doors | player `SimpleInteraction`; driver `CloseVehicleDoors` (`SetTruckDoorsOpen`) |
| `LiftBox_C.InventoryComponent` | `UInventoryComponent` | Goods on the carried pallet | `ExportInventoryItems` from the truck; exported to the warehouse on drop |
| `LiftBox_C.Shelf`, `CanPlace` | ref, bool | The rack under the crosshair and whether the pallet can go there | `LiftBoxShelvFind` (line trace from the player's eyes) every tick |
| Who holds the pallet: `AGSSCharacterBase.HandleActor` | `AActor*` | The carrier | `SetHandleActor` / `ReleaseHeldItem` (`interaction.md`) |
| `AGSSPlayerState.ItemInventory` `Slots` | `FSlotStruct[]` | **Warehouse stock.** The pallet drops into the local player character's `ItemInventory` (or `AirplaneItemInventory`), the same component | pallet drop |

## Flow

Sections A to F are trace `pc-order-and-delivery.log`; G is `2026-12-02_products-order-truck-spawn-second-order.log`. Delivery-status polling, the 0.2 s truck notification ticker, customers and animation are left out unless they matter.

**A. Opening the PC and the Delivery tab (0.301-4.329)**
1. (0.301) `Action_LPM_Pressed`, `ForceTraceLine`, `Computer_C:SimpleInteraction` (S), `GSS_NewHud:TryCreateGSSWidget` (N), `Money_Widget_WBP_C:Construct`, **`GSSPlayerState:GetMoney`** (N), `WBP_MainPC_C:Construct`, `MainPC:ChangeTab`, `PC_Home_C:Construct`.
2. (3.234) `PC_TopMenuButton:CustomOnClicked`, `PC_Delivery_C:Construct`, then `WBP_PC_Card_C:Construct` x3.
3. (4.284) Clicking the card: `PC_Selectable_Base_Tab_C:OnClicked`, `MainPC:ChangeTabByCard`, `WBP_ShopOrder_Animation_C:Construct`, `PC_Supply_Base_WBP_C:Construct`, `PC_SupplyBox_C:Initialize` x5, `PC_SupplySlot_C:Construct` x12, `CheckBuidlingHasProperlevel` (`InteractableActor:GetActorLevel` on `Gas_Station_1_BP`).
4. (4.329) `PC_OrderList_WBP_C:Construct`, `InventoryComponent:CalculateAndGetCurrentCappacity` on **`AirplaneItemInventory`**, `PC_OrderPreset_WBP_C:OnOpen` x3, `GSS_NewHud:GetOrderPresets`.
5. (4.329, then every ~1.0 s until 24.97) `PC_DeliveryStatus:CheckForDeliveryStatus(FTimeStruct)` (N), `GSSGameState_BP_C:DeliveryStatus`, `Delivery Status Old`, `GameManagerLibrary:GetAIManager`, `WBP_ShopOrder_Animation_C:StartDeliveryAnimation`. It pauses with the pause menu (21.16 to 23.97), so it runs on **game time** *(hypothesis: bound to `AGSSGameState.OnGameTimeUpdated`)*.

**B. Choosing products (5.903-7.103)**
1. (5.903) `PC_SupplySlot_C:BndEvt__PC_SupplySlot_ActionButton_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature`, `PC_SupplyBox_C:OnSlotClicked`, `PC_Supply_Base_WBP_C:OnSupplyClicked`, `OnClicked`, `CreateSlots`, `PC_Product_ItemSlot_C:Construct` x6, **`GSSGameState:GetProductBuyPrice`** x12, `GetProductCurrentPriceToAverageRatio` x12, `PC_ItemSlotBase_C:SetStockAmmount`, `GameplayHelper:GetAmountOfItemOnShelf`. Prices come from a per-day curve.
2. (7.103) Buy button: `PC_ItemSlotBase_C:BndEvt__PC_ItemSlot_BuyButtonProduct_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature`, `PC_Supply_Base_WBP_C:OnAddToCart`, **`PC_OrderList:AddToShoppingBasket(FBasketItemStruct)`** (N), `PC_OrderList_Position_WBP_C:Construct` / `UpdatePosition` / `SetStockAmount`. Purely local UI.

**C. Placing the order (8.220-9.889)**
1. (8.220) `PC_OrderList_WBP_C:BndEvt__PC_OrderList_WBP_BuccketButton_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature` (S): basket focus, no game effect.
2. (9.122) **`PC_OrderList:TryOrderProducts`** (N), top level (the native `BuyButton`). No UFunction children: the money check, `SubtractMoney`, `OrderProducts(...)` and the truck class load run as direct native calls *(hypothesis)*.
3. (9.139, next frame) `GSSGameState_BP_C:DeliveryStatus`, **`Money_Widget_WBP_C:MoneyUpdate`** x2, `WBPHud_Money_Anim_C:PlayMinusAnimation`, `QuestChallengeManager:StatUpdated`, **`GSSGameState:AddBoughtActor`** (N, one call per basket line), `PC_OrderList_Position_WBP_C:Destruct` (basket cleared).
4. (9.889) Escape: `WBP_MainPC_C:CustomEscape`, `GSS_NewHud:DestroyGSSWidget`, `WBP_MainPC_C:Destruct`.

**D. Truck spawn (11.806-12.839), 2.7 s after the order**
1. (11.806) `00_Vehicle_C:IsTouristBus` on `Default__ProductsTruck_BP_C` (spawn checks on the class default; the muted parent is `AIManager:TrySpawnVehicle`, see G). (11.823) Driver anim BP initialises.
2. (11.839) `SupBox_BP_C:ReceiveBeginPlay`, `ChangeInventory`, `UpdateItemBox`; `ProductsTruck_BP_C:ReceiveBeginPlay`; `VehiclePart:UpdateVehiclePart` on both doors.
3. (11.839) **`AIManager_BP_C:SetupDeliveryCars`, then `AIManager:SetupDeliveryCars(Character, Vehicle)`** (N):
   - `ProductsTruck_BP_C:IsProductsDeliveryTruck`, `GSSFunctionLibrary:LoadTaskIfNeeded`
   - **`ProductsTruck_BP_C:LoadInventoryTruck(Target)`, `Old Load Inventory Truck`, `InventoryComponent:ExportInventoryItems`** from `ProductsInventory` into the truck's `ItemInventory`, then `SupBox_BP_C:ChangeInventory` and `OnInventoryUpdated_Event_0`, `UpdateItemBox` (the crate appears)
   - `GoToMagazine_C:InitializeTask` (the driver's task).
   The spawn trigger isn't visible here because the spawn tick was muted in this trace. Section G shows it is `AIManager_BP_C:TrySpawnVehicle`.
4. (12.006 to the end, every 0.2 s) `ProductsTruck_BP_C:IsProductsDeliveryTruck`, `GSS_Notification_Manager:CreateNotification` (side notification; caller muted, probably `ProductsTruck_BP_C:ReceiveTick`).
5. (12.839) `00_Vehicle_C:OnTimePassed`, `GSSFunctionLibrary:CreateObjectiveMarker`, `DeliveryMarker_BP_C:ReceiveBeginPlay`, `Find Delivery Marker Class`.

**E. Arrival (94.821), 83 s of driving after the spawn**
1. (94.821) `BTT_LeaveCar_C:ReceiveExecuteAI`, `ProductsTruck_BP_C:VehicleInteractMode` (the truck parks; the doors become interactable). No other "arrived" event exists. The driver stays in the cab (`vehicles.md`).

**F. Unloading (95.189-99.139)**
1. (95.189) `TruckDoor_L_BP_C:SimpleInteraction` (S), `OpenDoorR`. (95.722) the same on `TruckDoor_R_BP_C`. Both doors are player-opened, both checked by `Product:GetAllowInteraction` (N).
2. (96.455) Empty-handed LMB on the crate: **`SupBox_BP_C:SimpleInteraction`** (S):
   - `GameplayStatics:BeginDeferredActorSpawnFromClass` / `FinishSpawningActor`: `LiftBox_C:ReceiveBeginPlay` (**a new pallet actor**), `CreateObjectiveMarker` x2 (drop-target markers)
   - `GSSCharacterBase:SetHandleActor` (N), `UpdateHandleActor`, `OnHandleActorUpdated`, `GSS_ThrowMiniGame_WBP_C:CustomEvent_0` (the player now holds the pallet)
   - **`InventoryComponent:CleanInventory`** on the pallet, then **`ExportInventoryItems`** from `SupBox_BP_C.TruckInventory` into it, `SupBox_BP_C:OnInventoryUpdated_Event_0`, `UpdateItemBox` (the crate empties).
3. (99.122) LMB while carrying: **`LiftBox_C:InpActEvt_LPM_K2Node_InputActionEvent_1`** (S):
   - **`InventoryComponent:ExportInventoryItems`** from the pallet into the player's `ItemInventory`, `MagazineShelf_C:OnInventoryUpdated_Event_0`, `RefreshShelvs` on `MagazineShelf2_5` and `MagazineShelf3` (**goods are in the warehouse**)
   - `LiftBox_C:ReceiveDestroyed`, `ObjectiveMarker_BP_C:ReceiveDestroyed` x2, `GSSPlayerCharacter:ReleaseHeldItem`
   - `SupBox_BP_C:OnInventoryUpdated_Event_0`
   - **`GoToMagazine_C:FinishBeginTask`**, `TaskBase:FinishBeginTask`, `WBP_3D_Dialog_C:PlayDialogue` (driver line), `GoToMagazine_C:CloseVehicleDoors`, `ProductsTruck_BP_C:SetTruckDoorsOpen`, `OpenDoorR` on both doors (closing), `TaskBase:FinishEndTask`, `GoToHome_C:InitializeTask` / `StartTask`.
4. (99.139) `BTT_DriverToNextTarget_C:ReceiveExecuteAI`, `VehicleInteractMode` (the truck drives off).

One carry unloads the whole order. **No `AddSoftItem` is involved.** Every `AddSoftItem` in this trace is trunk loot (`BackMask:AwardProduct`) or customer shopping (`TakeProduct_Base_C`); see `customers.md`.
`GoToMagazine_C`'s tick reads `InventoryComponent:IsEmpty` on the truck's `ItemInventory` and the local player's `GetHandleActor`, so the driver leaves once the truck is empty and the pallet is no longer in that machine's player's hands *(hypothesis: on the host this checks the host's player only)*.

**G. Spawn tick and a refused second order (2026-12-02, 48.680-71.750)**
1. (48.680) `PC_OrderList:TryOrderProducts` (N), then `GSSGameState_BP_C:DeliveryStatus`, money widgets, `QuestChallengeManager:StatUpdated`, `GSSGameState:AddBoughtActor`, basket lines destroyed, as in C. One snack line cost $42: $17 of goods plus the $25 fee.
2. (50.811, 2.1 s later) The ordinary spawn tick: `AIManager_BP_C:TrySpawnVehicle`, `AIManager:TrySpawnVehicle` (N), which calls `00_Vehicle_C:IsTouristBus` twice on `Default__ProductsTruck_BP_C`. Customer cars come from the same tick before and after.
3. (50.861) The truck flow from D3: `SupBox_BP_C:ReceiveBeginPlay`, `ProductsTruck_BP_C:ReceiveBeginPlay`, `AIManager:SetupDeliveryCars` with driver `Delivery_NBM_v02_C`, `LoadInventoryTruck`, `ExportInventoryItems` on `ProductsInventory` into the truck, `SupBox_BP_C:ChangeInventory`, `AI_Human_C:StartAI`, `GoToMagazine_C:InitializeTask` / `StartTask`. Vehicle details in `vehicles.md`.
4. `AIManager:SpawnAICharacter`, `SpawnAICharacterSynchronously` and `GetCharacterRequiredByVehicle` never appear: the spawn is native code inside `TrySpawnVehicle`.
5. (71.733, truck still on the road) Second order: `PC_OrderList:TryOrderProducts` (N), `GSSGameState_BP_C:DeliveryStatus`, then **`GSSBaseWidget:ShowMessageOnScreen`** with `AllertMessage_C`. No money widget, no `StatUpdated`, no `AddBoughtActor`, the basket lines stay. Nothing merges into the pending order and no second truck spawns.

The trace ends at 106 s with the truck still driving, so arrival and unloading are only in A to F.

## Hook points

Natives called from Blueprint bytecode (`ExportInventoryItems`, `SetupDeliveryCars` from its BP override) can't be skipped (ADR 0002); block their Blueprint callers.

| Function | Pre/Post | Use |
|---|---|---|
| `PC_OrderList:TryOrderProducts` (N) | pre | Top level from the native button, so blockable. **Client (target):** block it, read `OrderBasket` / `OrderCards`, send `ProductOrderRequest`, clear the basket on the host's `ok`. Today it runs locally. A refused order shows only `GSSBaseWidget:ShowMessageOnScreen` and no `AddBoughtActor` |
| `GSSGameState:AddBoughtActor` (N) | post (host) | The only visible **commit signal**, with the class and amount per basket line |
| `AIManager_BP_C:TrySpawnVehicle` (S) | skip (client, shipped) | `ClientAuthority` blocks it on clients to stop local customers, and the delivery truck spawns from the same tick. So a client's own order probably gets no truck today *(hypothesis: check the client log after a client order)*. The host's tick has to send it |
| `GSSPlayerState` money | poll | **Shipped:** `MoneyShare` polls the wallet, which catches the native `SubtractMoney` |
| `AIManager_BP_C:SetupDeliveryCars` (S) | post (host) | **Delivery spawn detection.** Truck, driver and kind in one call. Hand them to spawn sync (`ADDING.md`) with a kind flag, plus `DeliveryCargo`. **Client:** block it for a replica truck so it doesn't pull from a local `ProductsInventory` |
| `MagazineShelf_C` `Inventory` slots | poll | **Shipped:** `WarehouseShare` reads the warehouse twice a second and shares every change |
| `TruckDoor_L_BP_C` / `TruckDoor_R_BP_C:SimpleInteraction` (S) | post | Broadcast `TruckDoor`. Cosmetic, but other players must be able to see in. A client click on a replica door goes to the host (call forwarding) |
| `SupBox_BP_C:SimpleInteraction` (S) | pre | **Client:** block it and send `UnloadRequest(truckId)`. The host grants one carrier per truck, empties the truck cargo and tells the carrier to spawn its pallet locally |
| `LiftBox_C:InpActEvt_LPM_K2Node_InputActionEvent_1` (S) | allow | The drop exports into the carrier's own warehouse, which `WarehouseShare` already shares. Broadcast `PalletGone` for the puppet |
| `LiftBox_C:ReceiveDestroyed` | post | Remove the remote puppet pallet. On a carrier disconnect the host puts the cargo back into the truck |
| `GoToMagazine_C:FinishBeginTask` / `CloseVehicleDoors` | skip (client) | Driver AI is host-only. The doors close via `TruckDoor` and the truck leaves via replication |
| `PC_DeliveryStatus:CheckForDeliveryStatus` / `GSSGameState_BP_C:DeliveryStatus` | none | The PC UI asks the AI manager whether a delivery truck exists. **Shipped (untested):** no hook; the client keeps the host's queued or travelling vehicles in its own `ComingVehicles` (`DeliveryStatusShow`, see Sync design) |
| `00_Vehicle_C:OnTimePassed`, `CreateObjectiveMarker` | allow | Local markers. Fine on every machine if the replica truck runs it |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Basket contents, browsing, presets | ordering player's UI | Local only |
| Prices and total cost (incl. `DeliveryCost` / threshold) | the ordering machine today; the buy curve is a fixed `UCurveFloat` sampled by the synced day, so every machine gets the same price. Target: **host** recomputes | Show the local estimate |
| Money check and payment | **one shared wallet on the host**. Shipped: the client's game charges its mirrored wallet and `MoneyShare` sends the change | Nothing extra |
| Pending order (`ProductsInventory`), order history, `AddBoughtActor` stats | today the ordering machine. Target: **host**, which fills its own `ProductsInventory` from a forwarded order (probe 1 shows `AddSoftItem` lands there) | Get `DeliveryState` for the UI |
| Delivery truck spawn, timing, route, driver | **host** (AI). No special spawn call is needed: the host's own `TrySpawnVehicle` tick sends the truck once the order is pending there. For a client's order the host fills its `ProductsInventory` (and probably whatever marks the delivery as coming, maybe `ComingVehicles`) and its tick does the rest *(hypothesis, needs the host-side probe)*; then spawn sync replicates it. Only one products truck at a time, so the host refuses a second order while one is on the road | Replica truck and driver; block `AIManager_BP_C:SetupDeliveryCars` for it; suppress the client's own truck once the host's replicates |
| Truck cargo | **host** | Apply `DeliveryCargo` to the replica `SupBox` (visual) |
| Truck doors | any player, relayed by the host | Apply `TruckDoor` |
| Taking the pallet (one carrier per truck) | **host-arbitrated**, first request wins | Wait for the grant; otherwise "in use" |
| Pallet drop into the warehouse | the carrier's machine, into its own warehouse; `WarehouseShare` makes it shared (shipped) | Nothing extra |
| Driver leaving | **host** (`GoToMagazine_C`) | Replica follows |

## Sync design (draft)

### Placing a client's order on the host: three probes (2026-12-01, level 2 save)

1. **Goods put straight into `AGSSGameState.ProductsInventory`** (`AddSoftItem`, soft class built in place) land there (slots 0 to 1), but **no truck comes**. The pending inventory doesn't summon a delivery.
2. **A real PC order, watched around `PC_OrderList:TryOrderProducts`:** `ProductsInventory` is still empty right after the call returns, and is filled **1.15 s later**, together with `AIManager:SetupDeliveryCars`. `UAIManager.VehiclesToSpawn` and `ComingVehicles` don't change. So the order button starts an async load of the truck class; when the load finishes, native code spawns the truck and fills the pending order. None of that is visible as a UFunction.
3. **`OrderProducts(ProductsTruck, PlayerState, Player)` on an off-screen order widget** (created with `WidgetBlueprintLibrary::Create`; the native `PC_OrderList` was used because the Blueprint class wasn't loaded) **crashed the game** (null read inside native code).

So the host can't place an order without its PC screen open. Driving the real order widget is still possible in principle (load `PC_OrderList_WBP_C` first), but fragile.

The 2026-12-02 trace (Flow G) changes the plan: the truck comes from the ordinary `TrySpawnVehicle` tick, not from the order call, so there is no spawn function to call. Probe 1 shows pending goods alone aren't enough, so the order also sets something the spawn tick checks, probably in `UAIManager` (`ComingVehicles`, `VehiclesToSpawn`) or a native delivery flag. Next probe on the host: after a real order, diff `UAIManager` and `AGSSGameState` before and after `TryOrderProducts`, then reproduce that change plus `AddSoftItem` without the PC and wait for a truck.

2026-12-04 client test: a client's goods added to the host's `ProductsInventory` waited 90 s with no truck and no icon on either side, then went to the warehouse, which confirms probe 1. Bytecode then pointed at `ComingVehicles` as the spawn queue (see State), so the host now queues the truck there itself (below). *Untested in game.*

### Implemented instead: shared warehouse (protocol 7, `game/shop/WarehouseShare`)

Each player orders and unloads in their own game, as in solo play. Money is one shared wallet (`money.md`). The **warehouse** is shared too:
- Each side finds the warehouse inventory through a rack (`MagazineShelf_C.Inventory`) and reads its `Slots` (`FSlotStruct`, 0x78 bytes: soft item class at 0, quantity at 0x28) twice a second.
- **Client:** sends each change as `WarehouseDelta` (type 55: item class path, `i32 delta`).
- **Host:** applies it with `AddSoftItem` / `RemoveSoftItem` and broadcasts `WarehouseStock` (type 54). Its own changes go out the same way.
- **Join:** the host sends `WarehouseContents` (type 53), and the client sets its warehouse to exactly that.
- Items are addressed by soft class path, so a client applies them even when it hasn't loaded that product class. `[Sharing] ShareWarehouse` (default on) turns it off.

Still per player: the delivery truck (only the ordering player sees it, and on a client probably not even that, see Hook points), the pending order and the PC delivery status. The next section shares the truck and the PC delivery status.

### Implemented: shared delivery truck and client orders (game/shop/delivery)

Untested in game. Switched on with `ShareCustomers` and `ShareWarehouse` together; no new setting.

**The host's truck** (`DeliveryShare`, `DeliveryReplicas.cpp`, `TruckParts`). The truck already reaches clients as a customer car, so it is named by that car's id (`CustomerShare::host_cars`).
- Host polls every products truck 4 times a second, and on the tick after a door click, a `VehicleInteractMode` call, a client's door message or a pallet grant: parked (post hook on `ProductsTruck_BP_C:VehicleInteractMode`, `bEnable`), `TruckDoor_L_BP_C` / `TruckDoor_R_BP_C.bOpen`, and the truck's `ItemInventory` slots. A truck the hook has not seen yet is read once with `GSSWheeledVehicle:GetVehicleInteractMode()` (native, BlueprintPure; the flag `VehicleInteractMode` sets, saved as `FSavedVehicles.InteactionMode`), so a truck parked before the session started is reported parked. Log: `products truck N is already parked`. The driver's `GoToMagazine_C` task can't tell: it runs from the spawn, and the products driver never leaves the cab (`vehicles.md`). Every change goes out as `DeliveryTruck` (type 130: truck, flags parked / left / right / gone, cargo list); joiners get the same message for each live truck.
- Client applies it to the replica on the tick after it arrives (and 4 times a second, for a replica that spawns later): `VehicleInteractMode(bEnable)` on a parking change (then physics off again), `OpenDoorR` where a door differs, and the replica's own `ItemInventory` set to the cargo with `AddSoftItem` / `RemoveSoftItem`, then `SupBox_BP_C:ChangeInventory` and `UpdateItemBox`, so the crate looks loaded.
- A client clicking a replica door lets the click run and sends `TruckDoor` (131: truck, door, open); the host does the same on its truck and the poll tells everyone.
- **The pallet, host-arbitrated.** On a client, `SupBox_BP_C:SimpleInteraction` on a replica is blocked and becomes action 20 (take pallet, entity = truck id, no args). The host grants the first request for a truck with goods: it removes the goods from its truck (its driver sees an empty truck and leaves) and answers with an encoded `DeliveryTruck` holding the cargo. The client sets its replica's inventory to exactly that cargo and runs the blocked `SimpleInteraction` itself, so the game builds the pallet from it as in solo play. The drop goes into the client's warehouse. A second request, or one for an empty truck, is denied.
- **Why the client builds the pallet:** the pallet is made by the game's own interaction from an inventory, not from static data, so the only thing the mod supplies is the cargo list.
- **Exactly once.** The goods leave the host's truck once (on the grant), and only the host puts them into the shared warehouse, from its own record of the grant (`DeliveryHost::finish` / `release_all`, whichever comes first; the other then finds no grant).
  - The carrier sends `PalletDone` (132: truck, dropped) as soon as its pallet is gone. `dropped = 1`: the host adds the granted cargo to its warehouse. `dropped = 0` (the pallet could not be made): the goods go back on the truck.
  - A carrier that leaves with an open grant has the goods put into the host's warehouse.
  - The carrier's own game has the dropped goods too, so its `WarehouseShare` expects that gain from the grant on and keeps it out of its `WarehouseDelta`s (`core::ExpectedGains`, log `warehouse: +N <item> came from a delivery pallet the host counts itself; not sent`). Whatever has not shown up 5 s after the drop is forgotten (`... never showed up in this warehouse; the host's count stands`); the host's count then reaches the carrier as usual.
  - So the order of the drop, `PalletDone` and the carrier leaving no longer matters: before the drop, during it or right after it, the goods count once. (Reliable messages from one peer do arrive in order on both transports, ENet's reliable channel and Steam's reliable sends, but this no longer relies on it.)
- **Carried pallets are shown** (`PalletCarry`). Every machine reads its player's `GSSCharacterBase.HandleActor`; while it is a `LiftBox_C` it sends `PalletCarry` (134: sender, carrying, mesh path of the pallet's `StaticMeshComponent`, offset from the pawn in its facing, relative yaw) on start and stop and when the offset moves 15 cm or the yaw 10 degrees, at most 4 times a second. Start and stop are reliable; the moves are unreliable, and the last one is sent once more reliable half a second after they stop, by the carrier and again by the host for what it relayed (`core::StreamSettle`, as for `ToolCarry` in `interaction.md`). Each message carries the carrier's `seq`, and one that is not newer than the last taken from that player is dropped. The host relays it with the sender set and keeps the current carriers for joiners. The others spawn a `StaticMeshActor` with that mesh, no collision, attached to the carrier's puppet at the offset, and destroy it when the carry ends, the player leaves or the session stops. A real `LiftBox_C` is not spawned: it would trace for racks with the local controller (`LiftBoxShelvFind`) and bind input. Runs whenever `SyncPlayers` is on, for the host's pallets as well as clients'. *Guessed:* the pallet's look is one static mesh (the goods on it are not drawn if they are separate components).
- A client empties its replica trucks when a session stops, so a destroyed replica gives nothing back to its pending order.

**A client's own order** (`OrderForward`). A client's order pays from the shared wallet, but its spawn tick is skipped, so no truck comes.
- Client: a block hook on `PC_OrderList:TryOrderProducts` logs the basket and remembers the client's `ProductsInventory`; for 30 s anything new there is removed and sent to the host as `DeliveryOrder` (133: item list). An order while a host products truck exists is refused there (the game takes one delivery at a time), with the toast "Order refused: the delivery truck is still on its way" and the log line `client order refused: ...`.
- Host: adds the goods to its own `ProductsInventory` and holds the order for 90 s.
- Host: **queues the truck** (`DeliveryQueue`, `core::VehicleCall`): appends the `ProductsTruck_BP_C` class to `AIManager.ComingVehicles` (engine allocator, game thread), unless that class is already in it (the host's own order queued one; log `a products truck is already in the game's queue`) or a products truck is on the road (`GSSGameState.Vehicles`, checked again with a full object search right before queuing). While one is on the road it waits and queues once that truck is gone. Logs `queued a products truck for the client's order: ComingVehicles was X, now Y`. *Hypothesis:* the spawn tick sends what is in `ComingVehicles` and `SetupDeliveryCars` loads the pending goods into it, as for the game's own order.
- Host: every 0.5 s it watches for a products truck appearing in `GSSGameState.Vehicles` (`products truck ProductsTruck_BP_C is on its way, N s after this mod queued it`, next to `DeliveryShare`'s `products truck <id> is on its way`). An entry that leaves the queue with no truck within 15 s logs `... the queue didn't work`.
- Host fallback: whatever of a held order is still pending after 90 s moves straight into the warehouse (added there first, then removed from the pending order, item by item), with the reason logged (`still pending after 90 s: the products truck has waited in ComingVehicles for N s and the game hasn't sent it` while the entry is still queued, `... left ComingVehicles but isn't on the road` once it is gone without a truck; `(GSSGameState.bSpawnNewVehiclesIsBlocked is set)` is added when that flag is on). A truck that spawned took the goods, so the fallback then finds nothing. If the pending order is empty afterwards, the mod's own entry is taken back out of `ComingVehicles` so no empty truck comes. Held orders survive a session end in the host's pending order and leave with the next truck.
- *Unknown:* whether a client's `ProductsInventory` fills at all without a truck (probe 2 saw it fill together with the spawn). If not, the client logs `client order: nothing reached this game's pending order (ProductsInventory) within 30 s` and the goods are paid but not delivered.

**Host order probe** (`OrderProbe`). Only with `delivery` in `[Debug] ExtraLogging`, since each sample exports whole objects. On every host `TryOrderProducts` (and `PC_FuelOrder:TryOrderFuel`) the host logs each changed property of `AGSSGameState`, its `AIManager` and `ProductsInventory` (engine base classes left out) as the call returns and 0.1, 0.5, 1.5 and 4 s later (`order probe N: ... was X, now Y`). `AIManager.ComingVehicles` and `VehiclesToSpawn` are logged in full (short class names) before, as it returns, at each sample and on every tick in between where they change (`order probe N: 0.83 s after the order AIManager.ComingVehicles: ProductsTruck_BP_C; VehiclesToSpawn: ...`), so an entry added and consumed between samples still shows. This is the "host-side truck for a client's order" probe below.

**The PC delivery status on a client** (`DeliveryStatusShow`, `core::coming_kinds`). `GSSGameState_BP_C:Delivery Status Old` shows a delivery when the class is in the local `AIManager.ComingVehicles` (`Array_Find`), or when a live vehicle of that class in `GSSGameState.Vehicles` has a driver whose `CurrentActiveTask` is the delivery task (bytecode reads `GSSGameState.Vehicles`, `GSSWheeledVehicle.Driver`, `AICharacterBase.CurrentActiveTask`; the dump has the calls and fields only, not the branches, so the exact rule is *a hypothesis*). A replica has no AI driver, so the client puts the class into its own `ComingVehicles` instead:
- **What counts as coming** (checked 4 times a second): a host products truck whose last `DeliveryTruck` still has cargo (so until a player takes the pallet or the truck goes); a host tanker (`CustomerSpawn` with `vehicle_class` `OilTruck_BP_C`) whose driver's last `CustomerTask` is `GoToFuelMagazine_C`, or which has no task yet; a host painter (`vehicle_class` `RepaintTruck_BP_C`) that runs `GoToRepaintSpot_C` or has no task yet (`services.md`); a host garbage collector (`vehicle_class` `TrashTruck_BP_C`) that runs `GoToGarbage_C` or has no task yet (`maintenance.md`); and whatever the host has in its own `ComingVehicles` (`DeliveryComing`, type 135, bits 1 products, 2 fuel, 4 painters, 8 garbage truck, sent on change and to joiners), which covers the seconds between an order (the host's or a client's, `DeliveryQueue`) and the spawn. Each kind is held 3 s after its reason ends, so the step from queued to spawned doesn't flicker.
- **The entry:** exactly one `ProductsTruck_BP_C` / `OilTruck_BP_C` / `RepaintTruck_BP_C` / `TrashTruck_BP_C` in the client's `ComingVehicles` while that kind is coming, appended with the engine allocator (`ComingVehicles.cpp`, shared with `DeliveryQueue`), and taken out when it stops coming, when the session stops, or with the old `AIManager` on a map load. Logs `PC delivery status: showing the host's products truck` / `... fuel tanker` and `PC delivery status: the host's products truck is no longer coming`.
- **Stale entries:** any other entry of the products truck, tanker or garbage truck class is removed (`PC delivery status: took N stale ProductsTruck_BP_C out of ComingVehicles; nothing on a client sends it`). Nothing on a client sends them: the replica truck's own graph may add its class (`vehicles.md`, item 3), and so may the client's own order *(hypothesis)*. At the session's end they are all removed, so the client's own spawn tick, which runs again then, doesn't send an empty truck. Other `RepaintTruck_BP_C` entries are left to `PaintingOrders`, which takes the client's own painting order out of the queue itself (`services.md`). The client's own garbage order is swept: it is free and `GarbageOrders` asks the host either way (`maintenance.md`).
- **Nothing spawns:** the only spawn path seen is the `AIManager_BP_C:TrySpawnVehicle` tick, which `ClientAuthority` blocks on clients, and the bus event that fills `ComingVehicles` is blocked too. Other readers of `ComingVehicles` in the dump are the truck graphs, `AIHumanBase_BP_C`, `CarPartsTruck_BP_C` and the player controller's cheats. If anything still takes the mod's entry out while the delivery is on its way, it isn't put back (`PC delivery status: something took the ProductsTruck_BP_C out of ComingVehicles; ...`), so a hidden spawn path can't loop.
- *Unknown:* `PC_DeliveryStatus:CheckForDeliveryStatus` (native) turns `DeliveryStatus` into `StartDeliveryAnimation(IsDeliveryOnTheRoad, bRoadBack)`. The queue branch most likely gives "on the road"; the host's own PC may show a "road back" stage after unloading that clients don't get *(hypothesis)*.

### Next messages

`truckId` / `palletId` are host-assigned entity ids (`EntityRegistry`).

| Message | Dir | Channel | Fields |
|---|---|---|---|
| ProductOrderRequest | C to H | reliable | `u8 orderType` (`EOrdersType`), `u8 storageType`, `u16 count`, then `count x {str itemClass, u16 qty}` |
| ProductOrderResult | H to all | reliable | `u8 playerId`, `u8 ok` (or reason: money, capacity, building level), `f32 cost`, `f32 fee` |
| DeliveryState | H to all | reliable | `u8 orderType`, `u8 state` (none / pending / on road / parked / leaving), `u32 truckId` (for the PC UI and join) |
| DeliveryCargo | H to all | reliable | `u32 truckId`, `u16 count`, `count x {str itemClass, i32 qty}` (empty = crate gone) |
| TruckDoor | C to H, H to all | reliable | `u32 truckId`, `u8 door` (L/R), `u8 open` |
| UnloadRequest | C to H | reliable | `u32 truckId` |
| PalletGranted / PalletDenied | H to C, H to all | reliable | `u32 truckId`, `u32 palletId`, `u8 carrierId`, cargo as in `DeliveryCargo` |
| PalletGone | H to all | reliable | `u32 palletId` |

The request/result pairs can use the generic actions in `core/session/Actions.h` instead of new message types. Join-in-progress needs `DeliveryState`, the truck replica with `DeliveryCargo` and door states, and any carried pallet.

## Open questions / next traces

- [x] **Money ownership.** One shared wallet on the host, shipped (`MoneyShare`, `money.md`).
- [x] **When is the pending order filled?** 1.15 s after `TryOrderProducts` returns, together with the truck spawn (probe 2).
- [x] **How should the host execute a client's order?** Not through the order widget: filling `ProductsInventory` brings no truck, and `OrderProducts` on an off-screen widget crashes. Orders stay local and the warehouse is shared; a host-side truck spawn is the next probe.
- [x] **Which object owns the warehouse `ItemInventory`?** `AGSSPlayerState.ItemInventory`, per player, the wallet's own component. `WarehouseShare` makes it one shared warehouse; tested with two instances.
- [x] Which inventory is the truck's? `AGSSWheeledVehicle.ItemInventory`. `Old Load Inventory Truck` exports into it and passes it to `SupBox_BP_C:ChangeInventory`, which stores it as `TruckInventory` (bytecode).
- [x] Is `ExportInventoryItems` a move or a copy? A move: after each export the source broadcasts `OnInventoryUpdated` and the crate empties (trace), and `GoToMagazine_C` waits for the truck's `IsEmpty`.
- [x] Is `GetProductBuyPrice(Curve, DayOffset)` deterministic per day? Yes *(hypothesis)*: it samples a `UCurveFloat` from the item data at the day, and no random price field exists in the headers. The day is synced (`ClockShare`).
- [x] RNG: none in the order path. The driver class comes from the AI manager on whichever machine spawns the truck; once the host spawns it, spawn sync sends the class.
- [x] Where can the pallet be dropped? On a warehouse rack under the crosshair: `LiftBoxShelvFind` line-traces from the player's eyes and sets `Shelf` / `CanPlace`; the drop exports into the local player's `ItemInventory` (`AirplaneItemInventory` for airport pallets).
- [x] **Trace: truck spawn path and a second order** (`2026-12-02_products-order-truck-spawn-second-order.log`, Flow G). The truck comes from the ordinary `AIManager_BP_C:TrySpawnVehicle` tick, 2.1 s after the order; the `SpawnAICharacter*` calls never appear. A second order while the truck is on the road is refused (no charge, basket kept): it neither merges nor sends a second truck.
- [ ] **Check in game: the PC delivery status on a client.** Host orders products, then fuel; the client's PC Delivery tab should show the truck (and the fuel line the tanker) on the road from a few seconds after the order until the pallet is taken (or the fuel poured). Client log: `PC delivery status: showing the host's products truck`, later `... is no longer coming`, and no `something took the ... out of ComingVehicles`.
- [ ] **Check in game: the queued truck for a client's order** (2026-12-04 fix). Client orders; the host log should show `queued a products truck`, then `products truck ProductsTruck_BP_C is on its way` and no `went straight into the warehouse`.
- [ ] **Probe: host-side truck for a client's order.** What does the order set besides `ProductsInventory` that makes the spawn tick send a truck (probe 1: the goods alone don't)? Diff `UAIManager` and `AGSSGameState` around a real `TryOrderProducts`, reproduce it with `AddSoftItem` and no PC, and wait for the truck.
- [ ] **Client order today.** Does a client's own order get a truck while `ClientAuthority` blocks `AIManager_BP_C:TrySpawnVehicle`? Order on a client and look for the truck and the `skipped customer car spawn` log line.
- [x] **Pallet edge cases** (seen in game on 2026-12-09): a pallet can't be put down or thrown. RMB puts it back in the truck. On a client that leaves the goods in the replica's crate, so `DeliveryShare::watch_pallet` sends `PalletDone` with `dropped` false and the host puts them back on its own truck. What a quick save does with a carried pallet is still untraced.

### Deferred

- What `TryOrderProducts` does natively (fee as `EEconomyDetailedYieldType::DELIVERY`, `UEconomyTracker:ProductBought`): economy stats only; the wallet poll already catches the payment.
- Order limits (`GetBasketCapacity`, `CheckBuidlingHasProperlevel`, `HasEnoughMoney`): each client checks against its mirrored wallet and warehouse, so a refused order needs no sync.
- Collectible-card orders (`BuyCards`), airport storage (`IsAirplane`, DLC), car-part and ice-cream orders: same mechanism, after products.

## Sources

- Trace: `research/traces/2026-12-01_pc-order-and-delivery.log` (PC 0.3-9.9 s, truck spawn 11.8-12.8 s, arrival 94.8 s, unload 95.2-99.1 s, summary block)
- Trace: `research/traces/2026-12-02_products-order-truck-spawn-second-order.log` (order 48.7 s, spawn tick 50.8 s, marker 51.9 s, refused second order 71.7 s, summary block)
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`): `GSS2.hpp` (`UPC_OrderList`, `UPC_OrderList_Position`, `UPC_OrderPreset`, `UPC_DeliveryStatus`, `UMainPC`, `AGSSGameState`, `AGSSPlayerState`, `AGSSCharacterBase`, `UAIManager`, `UInventoryComponent`, `AItemBox`, `ASupBox`, `UEconomyTracker`, structs `FBasketItemStruct`, `FAllPlayerOrders`, `FTimeStruct`, `FSlotStruct`, `FGameStateSave`), `GSS2_enums.hpp` (`EOrdersType`, `EEconomyDetailedYieldType`, `EStorageType`)
- Bytecode (`research/dumps/build-22000268-full/bytecode/`): `AIManager_BP_C`, `ProductsTruck_BP_C`, `SupBox_BP_C`, `LiftBox_C`, `GoToMagazine_C`, `TruckDoor_L_BP_C`, `TruckDoor_R_BP_C`, `GSSGameState_BP_C`
- Mod: `mod/GSSCoop/src/game/shop/WarehouseShare.cpp`, `game/economy/MoneyShare.cpp`, `game/customers/ClientAuthority.cpp`
