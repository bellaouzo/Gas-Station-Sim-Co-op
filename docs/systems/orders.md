# Product orders & delivery

> **Status:** draft.
> **Sources:** `research/traces/2026-12-01_pc-order-and-delivery.log` (level 2 save, 0.3-144.6 s), dump build `research/dumps/build-22000268`.

## Summary

Covers ordering shop products on the office PC (Delivery tab), paying for them, the delivery truck that brings them, and unloading the truck into the warehouse.
In co-op, an order must be paid once from the shared money, one truck must arrive for everyone, and the goods must land once in the shared warehouse.
Key findings:
- **The whole order is one pallet.** Goods never exist as product actors. They move between `UInventoryComponent`s with `ExportInventoryItems`: pending order (`AGSSGameState.ProductsInventory`) → truck → carried pallet (`LiftBox_C`) → warehouse.
- **There is no delivery countdown.** The truck spawned 2.7 s after the order and drove in for about 83 s. The PC "delivery status" is derived from the live AI truck, not from a stored ETA.
- **Money is per player (`AGSSPlayerState`).** The payment happens inside native `PC_OrderList:TryOrderProducts`, so no money UFunction shows up in the trace.

The trace covers the whole flow. The player placed one order, the truck arrived, the player opened both doors, carried the pallet into the warehouse, and the driver left (99.1 s). Fuel ordering (`UPC_FuelOrder`) is **not** touched by this trace.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AComputer` → `Computer_C` (`/Game/Blueprints/Buildings/Computer`) | native → BP | The office PC. `SimpleInteraction` opens `WBP_MainPC_C` |
| `UMainPC` → `WBP_MainPC_C` (`/Game/NewUI/PC/`) | native → BP widget | PC shell: `ChangeTab`, `ChangeTabByCard`, `GetCurrentTab` |
| `PC_Delivery_C : PC_Selectable_Base_Tab_C` (`/Game/NewUI/PC/PcTabs/`) | BP widget | The Delivery card/tab. Opens the supply screen |
| `PC_Supply_Base_WBP_C` (instance `PC_Supply_Products_WBP_C`), `PC_SupplyBox_C`, `PC_SupplySlot_C`, `PC_Product_ItemSlot_C : PC_ItemSlotBase_C` (`/Game/NewUI/PC/PcInnerTabs/`) | BP widgets | The catalogue: category boxes (gated by `CheckBuidlingHasProperlevel`), product slots with price and stock (`SetStockAmmount`), the buy button (`BuyButtonProduct` → `OnAddToCart`) |
| `UPC_OrderList` → `PC_OrderList_WBP_C` | native → BP widget | **The basket and the commit.** `OrderBasket` (`TArray<FBasketItemStruct>`), `OrderCards`, `DeliveryCost`, `DeliveryTreshold`, `VehicleToSpawn`. `AddToShoppingBasket`, `GetBasketCost(bool& WasFeeAdded)`, `GetBasketCapacity`, **`TryOrderProducts`**, `OrderProducts(Vehicle, PlayerState, Player)`, `BuyCards`, presets |
| `UPC_OrderList_Position` → `PC_OrderList_Position_WBP_C` | native → BP widget | One basket line (`UpdatePosition`, `SetStockAmount` → `GameplayHelper:GetAmountOfItemOnShelf`) |
| `UPC_OrderPreset` → `PC_OrderPreset_WBP_C` | native → BP widget | Saved basket presets (`GSS_NewHud:GetOrderPresets`, save `FGameStateSave.ProductsPreset`) |
| `UPC_DeliveryStatus` → `WBP_ShopOrder_Animation_C` (`/Game/UI/`) | native → BP widget | The "truck on the road" animation. `CheckForDeliveryStatus(FTimeStruct)` → `GSSGameState_BP_C:DeliveryStatus` → `StartDeliveryAnimation(IsDeliveryOnTheRoad, bRoadBack)` |
| `AGSSGameState` → `GSSGameState_BP_C` → `GSSGameState_BP_AiManger_C` | native → BP | `ProductsInventory` (**pending order stock**, *hypothesis, strongly supported*), `MainPlayerOrderM` (`FAllPlayerOrders`), `AddBoughtActor`, `GetProductBuyPrice(Curve, DayOffset)`, `GetProductCurrentPriceToAverageRatio`. BP: `DeliveryStatus(VehicleClass, bDelivery, TaskClass)` → `Delivery Status Old` → `GameManagerLibrary:GetAIManager` |
| `AGSSPlayerState` → `GSSPlayerState_BP_C` | native → BP | **Money**: `GetMoney`, `HasEnoughMoney`, `SubtractMoney(EEconomyDetailedYieldType, Quantity, money, bTrackEconomy, EMoneyType)`, `AddMoney(...)`, delegate `OnCharacterMoneyDelegate(Money, Difference, YieldType)`. Also has an `ItemInventory` |
| `UAIManager` → `AIManager_BP_C` (component `AIManager_BP1` on the game state) | native → BP | `SetupDeliveryCars(Character, Vehicle)` gives the driver its task and loads the truck. Fields `ComingVehicles`, `VehiclesToSpawn`, `DeliveryCharactersToSpawn`, `NBM_DeliveryCharactersToSpawn`, `DeliveryBox` |
| `ProductsTruck_BP_C : 00_Vehicle_C` (`/Game/Blueprints/Vehicles/`) | BP vehicle | The delivery truck. Child actors `SupBox`, `TruckDoor_L_BP`, `TruckDoor_R_BP`. `LoadInventoryTruck(Target)` → `Old Load Inventory Truck(Target)`, `SetTruckDoorsOpen(bool)`, `VehicleInteractMode(bool)`, `IsProductsDeliveryTruck` |
| `TruckDoor_L_BP_C`, `TruckDoor_R_BP_C` (`.../VehicleParts/`) | BP `AVehiclePart` | Rear doors. `SimpleInteraction` → `OpenDoorR` (timeline) |
| `ASupBox : AItemBox` → `SupBox_BP_C` (`/Game/Blueprints/Items/`) | native → BP | The crate shown in the truck. `TruckInventory`, `bCanBePickedUp`. `ChangeInventory`, `UpdateItemBox`, `OnInventoryUpdated_CheatCheck`. `SimpleInteraction` spawns the pallet |
| `AItemBox` → `LiftBox_C` (`/Game/Blueprints/Items/LiftBox`) | native → BP | **The carried pallet.** `InventoryComponent` (from `AItemBox`), `OtherInventory`, `Shelf`, `CanPlace`, `Markers`, `IsAirplane`, `LiftBoxShelvFind`. LMB drops it into storage |
| `MagazineShelf_C` (`/Game/Blueprints/Buildings/`) | BP | Warehouse rack visuals (`Inventory`, `RefreshShelvs`), same as `shop.md` |
| `GoToMagazine_C : UIteractableActorTask` (`/Game/Blueprints/AI/Humans/Task/`) | BP AI task | The driver's task. Waits until the truck is unloaded, then `CloseVehicleDoors` and finishes |
| `DeliveryMarker_BP_C : AObjectiveMarker`, `ObjectiveMarker_BP_C` (`/Game/Blueprints/Events/`) | BP | HUD markers for the truck and for the pallet's drop target (`GSSFunctionLibrary:CreateObjectiveMarker`) |
| `OpenMagazine_C : AInteractableBuilding` | BP | The warehouse door lever. Used after the unload (103.3 s); not part of the delivery |
| `UEconomyTracker` (`ProductBought`, `AddNewDailyEconomyInfoOrder`) | native | Economy stats. Not seen in the trace (called natively, *hypothesis*) |
| `UQuestChallengeManager:StatUpdated` | native | Quest stat hook that fires on the order |
| Same pattern, not traced: `UPC_FuelOrder` (`fuel.md`), `UPC_GarbageDeliveryTab`, car-parts and ice-cream orders (`EOrdersType`), airport storage (`LiftBox_C.IsAirplane`, `SupBox_BP_C.IsAirplane`) | native/BP | Other PC orders that use the same delivery-vehicle mechanism *(hypothesis)* |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `UPC_OrderList.OrderBasket` (+ `OrderCards`) | `TArray<FBasketItemStruct{ItemToAdd, Quantity, RestockAmount, Price, DataTableItemName, ...}>` | The basket being built. **Local UI.** Note that `Price` is cached in the basket | `AddToShoppingBasket`, position edits, presets |
| `UPC_OrderList.DeliveryCost`, `DeliveryTreshold` | int32 | Delivery fee, and the basket value above which it is free *(hypothesis)* | data |
| `AGSSPlayerState` money (no field in the dump; `GetMoney`) | float | **Player money.** Per `PlayerState` | `SubtractMoney` inside `TryOrderProducts` *(hypothesis)* |
| `AGSSGameState.ProductsInventory` / save `FGameStateSave.ProductsInventory` | `UInventoryComponent` / `TArray<FSlotStruct>` | **Ordered goods not yet delivered** *(hypothesis: it is the source of the truck load)*. Saved, so an order survives a reload | Filled by the order *(not visible)*; emptied into the truck by `ExportInventoryItems` |
| `AGSSGameState.MainPlayerOrderM` (`FAllPlayerOrders`), save `PreviousOrderProducts` | struct | Order history ("previous order"), per `EOrdersType` | order commit *(hypothesis)* |
| `AGSSGameState` bought-actor stats | — | `AddBoughtActor(Class, Amount)` | order commit (1 call for 1 basket line) |
| `UAIManager.ComingVehicles` / `VehiclesToSpawn` | arrays | The delivery vehicle queued for spawning *(hypothesis)* | order commit → truck spawn |
| Truck cargo: `ProductsTruck_BP_C` inventory, mirrored by `SupBox_BP_C.TruckInventory` | `UInventoryComponent` (`ItemInventory`, *hypothesis*: the `AGSSWheeledVehicle.ItemInventory`) | What the truck carries | `LoadInventoryTruck` at spawn; emptied when the pallet is taken |
| `TruckDoor_*_BP_C` open state, `ProductsTruck_BP_C:SetTruckDoorsOpen` | bool | Rear doors | player `SimpleInteraction`; driver `CloseVehicleDoors` |
| `LiftBox_C.InventoryComponent` | `UInventoryComponent` | Goods on the carried pallet | `ExportInventoryItems` from the truck; exported to the warehouse on drop |
| Who holds the pallet: `AGSSCharacterBase.HandleActor` | `AActor*` | The carrier | `SetHandleActor` / `ReleaseHeldItem` (see `interaction.md`) |
| Warehouse `ItemInventory` (owner unconfirmed, see `shop.md`) | `UInventoryComponent` | Warehouse stock. The order UI reads `AirplaneItemInventory` capacity, which only exists on `AGSSCharacterBase`, so the warehouse is **probably on the player character** *(hypothesis)* | pallet drop |
| `GoToMagazine_C.Inventory` | `UInventoryComponent*` | The inventory the driver waits on *(hypothesis: the truck's)* | task init |

## Flow

Trace `2026-12-01_pc-order-and-delivery.log`. Delivery-status polling, the 0.2 s truck notification ticker, customers and animation are left out unless they matter.

**A. Opening the PC and the Delivery tab (0.301-4.329)**
1. (0.301) `Action_LPM_Pressed` → `ForceTraceLine` → `Computer_C:SimpleInteraction` (S) → `GSS_NewHud:TryCreateGSSWidget` (N) → `Money_Widget_WBP_C:Construct` → **`GSSPlayerState:GetMoney`** (N) → `WBP_MainPC_C:Construct` → `MainPC:ChangeTab` → `PC_Home_C:Construct`.
2. (3.234) `PC_TopMenuButton:CustomOnClicked` → `PC_Delivery_C:Construct`, then `WBP_PC_Card_C:Construct` ×3.
3. (4.284) Clicking the card: `PC_Selectable_Base_Tab_C:OnClicked` → `MainPC:ChangeTabByCard` → `WBP_ShopOrder_Animation_C:Construct`, `PC_Supply_Base_WBP_C:Construct` → `PC_SupplyBox_C:Initialize` ×5 → `PC_SupplySlot_C:Construct` ×12, `CheckBuidlingHasProperlevel` (`InteractableActor:GetActorLevel` on `Gas_Station_1_BP`).
4. (4.329) `PC_OrderList_WBP_C:Construct` → `InventoryComponent:CalculateAndGetCurrentCappacity` on **`AirplaneItemInventory`**, `PC_OrderPreset_WBP_C:OnOpen` ×3 → `GSS_NewHud:GetOrderPresets`.
5. (4.329, then every ~1.0 s until 24.97) `PC_DeliveryStatus:CheckForDeliveryStatus(FTimeStruct)` (N) → `GSSGameState_BP_C:DeliveryStatus` → `Delivery Status Old` → `GameManagerLibrary:GetAIManager` → `WBP_ShopOrder_Animation_C:StartDeliveryAnimation`. It takes an `FTimeStruct`, and the polling has a gap during the pause menu (21.16 → 23.97), so it runs on **game time** (*hypothesis: bound to `AGSSGameState.OnGameTimeUpdated`*). It keeps polling after the PC closes until 24.97 (probably until the widget is garbage-collected, *hypothesis*).

**B. Choosing products (5.903-7.103)**
1. (5.903) `PC_SupplySlot_C:ActionButton` → `PC_SupplyBox_C:OnSlotClicked` → `PC_Supply_Base_WBP_C:OnSupplyClicked` → `OnClicked` → `CreateSlots` → `PC_Product_ItemSlot_C:Construct` ×6 → **`GSSGameState:GetProductBuyPrice`** ×12, `GetProductCurrentPriceToAverageRatio` ×12, `PC_ItemSlotBase_C:SetStockAmmount` → `GameplayHelper:GetAmountOfItemOnShelf`. Prices come from a per-day price curve (`GetProductBuyPrice(ProductPriceCurve, DayOffset)`).
2. (7.103) Buy button: `PC_ItemSlotBase_C:BuyButtonProduct` → `PC_Supply_Base_WBP_C:OnAddToCart` → **`PC_OrderList:AddToShoppingBasket(FBasketItemStruct)`** (N) → `PC_OrderList_Position_WBP_C:Construct` / `UpdatePosition` / `SetStockAmount`. Purely local UI; no prices are re-read at order time.

**C. Placing the order (9.122-9.889)**
1. (8.220) `PC_OrderList_WBP_C:BuccketButton` (S) clicked (basket focus; no game effect).
2. (9.122) **`PC_OrderList:TryOrderProducts`** (N), top level (the native `BuyButton`). No UFunction children: the money check, `SubtractMoney`, `OrderProducts(...)` and the `ProductsInventory` fill all run as direct native calls *(hypothesis)*.
3. (9.139, next frame) In this order: `GSSGameState_BP_C:DeliveryStatus`, then **`Money_Widget_WBP_C:MoneyUpdate`** ×2 → `WBPHud_Money_Anim_C:PlayMinusAnimation` (money went down, so `OnCharacterMoneyDelegate` fired, *hypothesis*), then `QuestChallengeManager:StatUpdated`, then **`GSSGameState:AddBoughtActor`** (N, one call for one basket line), then `PC_OrderList_Position_WBP_C:Destruct` (basket cleared).
4. (9.889) Escape → `WBP_MainPC_C:CustomEscape` → `GSS_NewHud:DestroyGSSWidget` → `WBP_MainPC_C:Destruct`.

**D. Truck spawn (11.806-12.839), 2.7 s after the order**
1. (11.806) `00_Vehicle_C:IsTouristBus` on `Default__ProductsTruck_BP_C` (spawn checks on the CDO). (11.823) Driver anim BP initialises.
2. (11.839) `SupBox_BP_C:ReceiveBeginPlay` → `ChangeInventory` → `UpdateItemBox`; `ProductsTruck_BP_C:ReceiveBeginPlay`; `VehiclePart:UpdateVehiclePart` on both doors.
3. (11.839) **`AIManager_BP_C:SetupDeliveryCars` → `AIManager:SetupDeliveryCars(Character, Vehicle)`** (N) →
   - `ProductsTruck_BP_C:IsProductsDeliveryTruck`, `GSSFunctionLibrary:LoadTaskIfNeeded`
   - **`ProductsTruck_BP_C:LoadInventoryTruck(Target)` → `Old Load Inventory Truck` → `InventoryComponent:ExportInventoryItems` on `ProductsInventory`** (N). This is the game-state pending inventory being copied into the truck. Then `SupBox_BP_C:OnInventoryUpdated_Event_0` → `UpdateItemBox` (the crate appears)
   - `GoToMagazine_C:InitializeTask` (the driver's task).
   The spawn trigger itself isn't visible (no UFunction parent). It is probably an async class load plus the AI spawn path *(hypothesis)*.
4. (12.006 → end, every 0.2 s) `ProductsTruck_BP_C:IsProductsDeliveryTruck` → `GSS_Notification_Manager:CreateNotification` (side-notification ticker; the caller is muted, probably the truck's `ReceiveTick`).
5. (12.839) `00_Vehicle_C:OnTimePassed` (truck, 1 s after spawn) → `GSSFunctionLibrary:CreateObjectiveMarker` → `DeliveryMarker_BP_C:ReceiveBeginPlay` → `Find Delivery Marker Class`.

**E. Arrival (94.821), 83 s of driving after the spawn**
1. (94.821) `BTT_LeaveCar_C:ReceiveExecuteAI` → `ProductsTruck_BP_C:VehicleInteractMode` (the truck parks; the doors become interactable). No other "arrived" event exists.

**F. Unloading (95.189-99.139)**
1. (95.189) `TruckDoor_L_BP_C:SimpleInteraction` (S) → `OpenDoorR`. (95.722) the same on `TruckDoor_R_BP_C`. Both doors are player-opened, and both checked by `Product:GetAllowInteraction` (N).
2. (96.455) Empty-handed LMB on the crate: **`SupBox_BP_C:SimpleInteraction`** (S) →
   - `LiftBox_C:ReceiveBeginPlay` (**a new pallet actor is spawned**) → `CreateObjectiveMarker` ×2 (drop-target markers)
   - `GSSCharacterBase:SetHandleActor` (N) → `UpdateHandleActor`, `OnHandleActorUpdated`, `GSS_ThrowMiniGame_WBP_C:CustomEvent_0` (the player now holds the pallet)
   - **`InventoryComponent:CleanInventory`** on the pallet (`InventoryComponent`), then **`ExportInventoryItems`** on the truck inventory (`ItemInventory`) → `SupBox_BP_C:OnInventoryUpdated_Event_0` → `UpdateItemBox` (the crate empties).
3. (99.122) LMB while carrying: **`LiftBox_C:InpActEvt_LPM`** (S) →
   - **`InventoryComponent:ExportInventoryItems`** on the pallet → `MagazineShelf_C:OnInventoryUpdated_Event_0` → `RefreshShelvs` on `MagazineShelf2_5` and `MagazineShelf3` (**goods are now in the warehouse**)
   - `LiftBox_C:ReceiveDestroyed` → `ObjectiveMarker_BP_C:ReceiveDestroyed` ×2 → `GSSPlayerCharacter:ReleaseHeldItem`
   - `SupBox_BP_C:OnInventoryUpdated_Event_0`
   - **`GoToMagazine_C:FinishBeginTask`** → `TaskBase:FinishBeginTask` → `WBP_3D_Dialog_C:PlayDialogue` (driver line) → `GoToMagazine_C:CloseVehicleDoors` → `ProductsTruck_BP_C:SetTruckDoorsOpen` → `OpenDoorR` on both doors (closing) → `TaskBase:FinishEndTask` → `GoToHome_C:InitializeTask` / `StartTask`.
4. (99.139) `BTT_DriverToNextTarget_C:ReceiveExecuteAI` → `VehicleInteractMode` (the truck drives off).

So one carry unloads the whole order. **No `AddSoftItem` is involved.** Every `AddSoftItem` in this trace is a customer car's trunk loot (`BackMask:AwardProduct`, 16.1 s, 49.6 s, 144.6 s) or customer shopping (`TakeProduct_Base_C`, 120.7 s and later). See `customers.md`.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `PC_OrderList:TryOrderProducts` (N) | pre | **Client:** block it. Read `UPC_OrderList.OrderBasket` (and `OrderCards`), send `ProductOrderRequest`, and clear the basket only on the host's `ok`. **Host:** let it run for the host's own orders |
| `GSSGameState:AddBoughtActor` (N) | post (host) | The only visible **commit signal**, with the class and amount per basket line. Use it to confirm a host-local order and broadcast `ProductOrderResult` |
| `GSSPlayerState` money (`SubtractMoney` / `AddMoney`, or `OnCharacterMoneyDelegate`) | post (host) | Broadcast `MoneyState`. The trace shows no money UFunction, so detect changes by polling `GetMoney`, by binding the delegate, or with `Money_Widget_WBP_C:MoneyUpdate` as a fallback |
| `AIManager:SetupDeliveryCars` (N) | post (host) | **Delivery spawn detection.** It gives the truck and driver. Send them as an AI replica (`customers.md` `SpawnCustomer`), plus `DeliveryCargo` |
| `ProductsTruck_BP_C:LoadInventoryTruck` (S) | pre (client) / post (host) | **Client:** skip it (its replica truck must not pull from a local `ProductsInventory`). **Host:** read the truck inventory → `DeliveryCargo` |
| `InventoryComponent:ExportInventoryItems` (N) | pre/post | **The goods mover** for every delivery step. **Client:** suppress it when the source is `ProductsInventory`, a truck or a `LiftBox_C`. **Host:** after it runs, broadcast the result (`DeliveryCargo`, `WarehouseStock`) |
| `TruckDoor_L_BP_C` / `TruckDoor_R_BP_C:SimpleInteraction` (S) | post | Broadcast `TruckDoor`. Cosmetic, but other players must be able to see in |
| `SupBox_BP_C:SimpleInteraction` (S) | pre | **Client:** block it and send `UnloadRequest(truckId)`. The host grants one carrier per truck. Then the client runs it locally, or the host tells it to spawn the pallet |
| `LiftBox_C:InpActEvt_LPM_K2Node_InputActionEvent_1` (S) | pre | **Client:** block it and send `PalletDropRequest(palletId, storage)`. The host does the export into the shared warehouse and broadcasts `WarehouseStock` + `PalletGone` |
| `LiftBox_C:ReceiveDestroyed` | post | Remove the remote puppet pallet. Also handle a disconnect while carrying (the host drops the pallet back into the truck) |
| `GoToMagazine_C:FinishBeginTask` / `CloseVehicleDoors` | skip (client) | Driver AI is host-only. The doors close via `TruckDoor` and the truck leaves via AI replication |
| `PC_DeliveryStatus:CheckForDeliveryStatus` / `GSSGameState_BP_C:DeliveryStatus` | post (client) | The PC UI asks the AI manager whether a delivery truck exists. A client replica truck may not be registered there, so override `bDelivery` from `DeliveryState` *(open)* |
| `00_Vehicle_C:OnTimePassed` → `CreateObjectiveMarker` | allow | Local markers. Fine on every machine if the replica truck runs it |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Basket contents, browsing, presets | ordering player's UI | Local only |
| Prices and total cost (incl. `DeliveryCost` / threshold) | **host** recomputes from `GetProductBuyPrice` for the current day. The cached `FBasketItemStruct.Price` from a client isn't trusted | Show the local estimate; apply the host total |
| Money check and payment | **host** (one shared wallet, see open questions) | Send `ProductOrderRequest`; apply `MoneyState` and `ProductOrderResult` |
| Pending order (`ProductsInventory`), order history, `AddBoughtActor` stats | **host** | Don't touch; get `DeliveryState` for the UI |
| Delivery truck spawn, timing, route, driver | **host** (AI) | Replica truck and driver only (`customers.md`); skip `SetupDeliveryCars` / `LoadInventoryTruck` |
| Truck cargo | **host** | Apply `DeliveryCargo` to the replica `SupBox` (visual) |
| Truck doors | any player, relayed by the host | Apply `TruckDoor` |
| Taking the pallet (one carrier per truck) | **host-arbitrated**, first request wins | Wait for the grant; otherwise "in use" |
| Pallet drop into the warehouse | **host** (the export into the shared warehouse) | Send `PalletDropRequest`; apply `WarehouseStock` (`shop.md`) |
| Driver leaving | **host** (`GoToMagazine_C`) | Replica follows |

## Sync design (draft)

### Placing a client's order on the host: three probes (2026-12-01, level 2 save)

1. **Goods put straight into `AGSSGameState.ProductsInventory`** (`AddSoftItem`, soft class built in place) land there (slots 0 → 1), but **no truck comes**. The pending inventory doesn't summon a delivery.
2. **A real PC order, watched before and after `PC_OrderList:TryOrderProducts`:** `ProductsInventory` is still empty right after the call returns, and is filled **1.15 s later**, together with `AIManager:SetupDeliveryCars`. `UAIManager.VehiclesToSpawn` (19 customer car classes) and `ComingVehicles` (empty) don't change. So the order button starts an async load of the truck class; when the load finishes, native code spawns the truck and fills the pending order from the basket. None of that is visible as a UFunction.
3. **`OrderProducts(ProductsTruck, PlayerState, Player)` on an off-screen order widget** (created with `WidgetBlueprintLibrary::Create`; the Blueprint class wasn't loaded, so the native `PC_OrderList` was used) **crashed the game** (null read inside native code).

So the host can't place an order without its PC screen open. Driving the real order widget is still possible in principle (load `PC_OrderList_WBP_C` first), but it is fragile.

### Implemented instead: shared warehouse (protocol 7, `game/WarehouseShare`)

Each player orders and unloads in their own game, as in solo play. Money is already one shared wallet (`money.md`). What becomes shared is the **warehouse**, so unloaded goods end up with everyone:
- Each side finds the warehouse inventory through a rack (`MagazineShelf_C.Inventory`) and reads its `Slots` (`FSlotStruct`, 0x78 bytes: soft item class at 0, quantity at 0x28) twice a second. It logs the inventory's owner once.
- **Client:** sends each change as `WarehouseDelta` (type 55: item class path, `i32 delta`).
- **Host:** applies it with `AddSoftItem` / `RemoveSoftItem` and broadcasts `WarehouseStock` (type 54). Its own changes go out the same way.
- **Join:** the host sends `WarehouseContents` (type 53), and the client sets its warehouse to exactly that.
- This covers deliveries, restocking shelves from the warehouse, and anything else that moves stock.
- Items are addressed by soft class path, so a client applies them even when it hasn't loaded that product class.
- `[Features] ShareWarehouse` (default 1) turns it off.

Still per player: the delivery truck itself (only the ordering player sees it, until vehicle replication), and the pending order and PC delivery status.

`itemId` is the shared item soft-class table from `shop.md`. `truckId` / `palletId` are host-assigned entity ids (`interaction.md`).

| Message | Dir | Channel | Fields |
|---|---|---|---|
| ProductOrderRequest | C→H | reliable | `u8 orderType` (`EOrdersType`), `u8 storageType`, `u16 count`, then `count × {u16 itemId, u16 qty}` |
| ProductOrderResult | H→all | reliable | `u8 playerId`, `u8 ok` (or reason: money, capacity, building level), `f32 cost`, `f32 fee`, `u16 count`, `count × {u16 itemId, u16 qty}` |
| MoneyState | H→all | reliable, on change | `f32 money`, `f32 delta`, `u8 yieldType` (shared with other systems; belongs in `protocol.md`) |
| DeliveryState | H→all | reliable | `u8 orderType`, `u8 state` (none / pending / on road / parked / leaving), `u32 truckId`, pending items `{u16 itemId, u16 qty}[]` (for the PC UI and join) |
| DeliveryCargo | H→all | reliable | `u32 truckId`, `u16 count`, `count × {u16 itemId, u16 qty}` (empty = crate gone) |
| TruckDoor | C→H, H→all | reliable | `u32 truckId`, `u8 door` (L/R), `u8 open` |
| UnloadRequest | C→H | reliable | `u32 truckId` |
| PalletGranted / PalletDenied | H→C, H→all | reliable | `u32 truckId`, `u32 palletId`, `u8 carrierId` |
| PalletDropRequest | C→H | reliable | `u32 palletId`, `u8 storageType` |
| PalletGone | H→all | reliable | `u32 palletId` (then `WarehouseStock` per item, see `shop.md`) |

Join-in-progress needs `MoneyState`, `DeliveryState`, the truck replica with `DeliveryCargo` and door states, and any carried pallet.

## Open questions / next traces

- [ ] **Money ownership.** Money lives on `AGSSPlayerState` (`GetMoney`, `SubtractMoney`). That means one wallet per player. Co-op needs one shared wallet: the host's `PlayerState`, mirrored on clients. Decide this once for all systems (`protocol.md`). `OrderProducts(Vehicle, PlayerState, Player)` takes the payer explicitly.
- [x] **When is the pending order filled?** 1.15 s after `TryOrderProducts` returns, together with the truck spawn (probe 2 above).
- [ ] **What does `TryOrderProducts` do natively?** Is the fee `EEconomyDetailedYieldType::DELIVERY` and the goods `PRODUCTS`? Does it call `UEconomyTracker:ProductBought`?
- [x] **How should the host execute a client's order?** It can't, without its PC screen: filling `ProductsInventory` brings no truck, and `OrderProducts` on an off-screen native widget crashes. Orders stay local, and the warehouse is shared instead (see above).
- [ ] Why does the truck spawn 2.7 s later? Is it an async load of `VehicleToSpawn`, `UAIManager.VehiclesToSpawn`, or a spawn-point tick? What happens with a second order while the truck is on the road (merged into `ProductsInventory`, or a second truck)?
- [ ] Which inventory is the truck's: `AGSSWheeledVehicle.ItemInventory` or the `SupBox` one? (The tracer doesn't log outers.)
- [x] **Which object owns the warehouse `ItemInventory`?** `AGSSPlayerState.ItemInventory` (logged by `WarehouseShare` on both instances), so it is per player, like the wallet. `WarehouseShare` makes it one shared warehouse; tested with two instances (a client's unloaded delivery reached the host's warehouse).
- [ ] Is `ExportInventoryItems` a move (source emptied) or a copy? `CleanInventory` runs on the pallet first, so it is probably a move.
- [ ] Where can the pallet be dropped (`LiftBoxShelvFind`, `CanPlace`, `Shelf`)? What happens if it is thrown (`GSS_ThrowMiniGame_WBP_C`) or the game saves while it is carried (`OnGameSaveStarted`)?
- [ ] Is `GetProductBuyPrice(Curve, DayOffset)` deterministic per day, or is there a random daily factor? It doesn't matter if the host prices every order.
- [ ] Order limits: capacity (`GetBasketCapacity` against the warehouse), building level (`CheckBuidlingHasProperlevel`), money (`HasEnoughMoney`). Trace a refused order (not enough money or space).
- [ ] Trace collectible-card orders (`BuyCards`), airport storage orders (`IsAirplane`), and car-part and ice-cream orders.
- [ ] RNG: none seen in the order path. The driver character is probably picked from `DeliveryCharactersToSpawn` at random *(hypothesis)*; the host decides it either way.

## Sources

- Trace: `research/traces/2026-12-01_pc-order-and-delivery.log` (PC 0.3-9.9 s, truck spawn 11.8-12.8 s, arrival 94.8 s, unload 95.2-99.1 s, summary block)
- Headers (`research/dumps/build-22000268/CXXHeaderDump/`):
  - `GSS2.hpp`: `UPC_OrderList`, `UPC_OrderList_Position`, `UPC_OrderPreset`, `UPC_DeliveryStatus`, `UPC_FuelOrder`, `UMainPC`, `AGSSGameState`, `AGSSPlayerState`, `AGSSCharacterBase`, `UAIManager`, `UInventoryComponent`, `AItemBox`, `ASupBox`, `UEconomyTracker`, structs `FBasketItemStruct`, `FAllPlayerOrders`, `FPlayerListOfOrdersM`, `FPreviousOrderM`, `FOrderPreset`, `FTimeStruct`, `FSlotStruct`, `FGameStateSave`
  - `GSS2_enums.hpp`: `EOrdersType`, `EEconomyDetailedYieldType`, `EMoneyType`, `EStorageType`
  - BP headers: `Computer.hpp`, `PC_Delivery.hpp`, `GSSGameState_BP.hpp`, `GSSGameState_BP_AiManger.hpp`, `ProductsTruck_BP.hpp`, `SupBox_BP.hpp`, `LiftBox.hpp`, `GoToMagazine.hpp`, `DeliveryMarker_BP.hpp`, `MagazineShelf.hpp`, `OpenMagazine.hpp`
