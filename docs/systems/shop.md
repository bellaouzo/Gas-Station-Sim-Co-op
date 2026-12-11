# Shop: shelves, stock & checkout

> **Status:** syncing. Shelves (protocol 5), the warehouse (protocol 7), the register lock (protocol 6) and remote checkout of host customers (protocol 18) ship. Not synced: shelf restock settings, the employee cashier and restocker (host-only with workers). Still to trace: the host marking a customer as served while a client checks it out (`TaskBase:StartAssistant`).
> **Sources:** `research/traces/2026-12-01_shelf-restock_warehouse-and-hand.log`, `research/traces/2026-12-01_register-checkout.log`, `research/traces/2026-12-01_register-checkout-params.log`, `research/traces/2026-12-01_probe-reads-shelf-trash-time.log` (all level 2 save), dump builds `research/dumps/build-22000268` and `research/dumps/build-22000268-full` (bytecode, UHT headers).
> **Needed by:** "Prices sync", "Host keeps a customer waiting while a client checks it out".

## Summary

Covers the warehouse stock, the sales shelves ("stands") in the shop, how products move between them, and the register checkout minigame where a customer pays for shop items.
In co-op, every player must see the same shelf contents and the same warehouse stock, and a product must never be duplicated or lost when two players stock at once. Only one player may run the register at a time, and a customer must pay exactly once.
Key findings: **stocking doesn't use boxes in this version.** Products move between abstract inventories (`UInventoryComponent`). A physical product actor exists only while a player carries one, or while it sits on the register belt during checkout. **Checkout touches no shelf or inventory.** It spawns throwaway product actors on the belt, and pays through `GSSPlayerState:AddMoney` on the *local* player state.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AShelf : AInteractableBuilding` (`/Script/GSS2.Shelf`) | native | A sales shelf. Owns `ItemInventory`, `Products`, `ProductsLines`, `CompatibileItemClasses`, and the restock settings (`RestockThreshold`, `bAutoRestock`, `RestockingData`). `AddProduct(ItemClass, Amount)`, `RemoveProduct(ItemClass, Amount)`, `GetItemAmount`, `GetShelfCapacity`, `GetProductCapacity`, `HasProductSpace`, `ReFillShelfes`. Delegates: `OnShelfCapacityChanged`, `OnShelfRestocked` |
| `00_Stand_C : AShelf`, with children `SmallStandFood_lvl1_C`, `BigStandSoftDrinks_lvl1_C` and the other `*Stand*_lvl1_C` classes (`/Game/Blueprints/Buildings/Shelf/`) | BP | Concrete shelves. `SimpleInteraction` takes the held product, hands one product to an empty-handed player (`interaction.md` flow I) or opens the restock toolbar |
| `ShelveToolBar_C` (`/Game/Blueprints/Widgets/Items/ShelveToolBar`) | BP widget | The restock UI opened at a shelf: `SetupRestocking`, `FindAvailableItems`, `CreateItemSlots`, `UpdateCurrentStock` |
| `InventorySlot_C` (`.../Widgets/Items/InventorySlot`) | BP widget | One product row in the toolbar: `Place5` / `PlaceAll` buttons, then `TryToPutItems`, then `CalculateItemsToPut`, then `PutItems` |
| `UInventoryComponent` (`ItemInventory`) | native | **Warehouse stock** (and every other inventory). `Slots`, `CurrentCapacity`, `MaxCapacity`, `money`; `AddSoftItem`, `RemoveSoftItem`, `RemoveFromInventorySoft`, `GetCapacityCondition`, `AddMoneyInventory`. Delegates `OnInventoryUpdated`, `OnMoneyStatuedUpdated` |
| `AMagazineShelf_C` (`/Game/Blueprints/Buildings/MagazineShelf`) | BP | The warehouse racks. Visual only: `OnInventoryUpdated_Event_0`, then `RefreshShelvs` redraws them from the warehouse inventory |
| `Inventory_Rework_C`, `Empty_InventoryItem_WBP_C`, `InventoryItem_WBP_C` (`/Game/UI/Inventory_Rework/`) | BP widgets | The player's inventory screen, opened from the tool radial menu. Clicking a product calls `SpawnDroppedItem` |
| `UGSSFunctionLibrary:RemoveFromSpecifiedPlayerInventory(WorldContext, Item, Amount, EStorageType)` | native | Removes stock from the warehouse (`WARE_HOUSE_STORAGE`) or airport (`AIRPORT_STORAGE`) storage |
| `Food_6_C`, `SoftDrink_6_C` and the other `Food_*` / `SoftDrink_*` classes (`/Game/Blueprints/Items/Food/`, `.../Items/SoftDrinks/`) : `AProduct : AItem` | BP | A product actor. Spawned only to be carried, or as a belt item during checkout (`CashShopScale`, `CashShopHoldZOffset`, `HandleLanding`) |
| `ACashShop : AInteractableBuilding` (`/Script/GSS2.CashShop`), child `CashShop_BP_C` (`/Game/Blueprints/Buildings/CashShop_BP`, object `CashShop_BP_2`) | native, BP child | **The register.** Native code owns the minigame: `MiniGameStart/Finish(AICharacter)`, `PutProductByCustomer`, `ShowProducts`, `SpawnItemOnBelt(ProductClass, CharOwner)`, `ScanProduct`, `OnProductHandled(bSuccess)`, `CancelMinigame`, `FinishCashGame`, `VerifyEndOfMinigame`, the sponge/durability logic and the queue points. The BP adds the mesh, the `Top/Mid/Bottom..Bottom3` belt spawn points, `StartedMiniGameCharacter` and every `UI_*` event |
| `UConveyorBeltComponent : UBoxComponent` (`ConveyorBeltComponent`) | native | The belt. `SetConveyorActivity(bNewActive)`, `IsConveyorActive`, `PushForce`. Spawn points are `UConveyorBeltSpawnLocComp` |
| `Cashing_Minigame_C` (`/Game/UI/Throw_Minigame/`) | BP widget | Checkout HUD (`MinigameWidgetRef`): counters, strike combo, `PlayProductFailX`, average time |
| `UGoToCash_C : UTaskCash : UIteractableActorTask : UGSSTask : UTaskBase` (`/Game/Blueprints/AI/Humans/Task/GoToCash`) | BP AI task | The customer's "queue and pay at the register" task. `StartTask`, `FinishBeginTask`, `OnTaskSuccess`, `OnTaskFailure`, `OnAnimEnd` |
| `UTaskBase` | native | `StartAssistant(Instigator)` / `StopAssistant` store the serving player in `Assistant`. `FinishBeginTask(ETaskResult, Reason)`, `FinishEndTask` |
| `AIHumanBase_BP_C` (`/Game/Blueprints/AICharacters/AIHumanBase_BP`) | BP | Customer base. `OnFinishedTask(TaskClass, RenownReason, TaskResult, TotalMoney, Instigator)`, then `Task Result(TaskClass, RenownReason, TaskResult, money, Instigator)` **pays the money and changes popularity** |
| `AGSSPlayerState` (`GSSPlayerState_BP_C`) | native | `AddMoney(DetailedYieldType, Quantity, money, bTrackEconomy, EMoneyType, ForcedYieldType)`, `SubtractMoney`, `GetMoney`, delegate `OnCharacterMoneyDelegate`. Has no money field of its own: the balance is probably `ItemInventory.money` *(hypothesis)* |
| `AGSSGameState` (`GSSGameState_BP_AiManger_C`) | native | `AddCashMoney(Count)` (register earnings stat), `UpdateHappyAngry(Count, Instigator, ERenown_Reasons, Reason)` (popularity), `CashShopRef` |
| `UEmployee_Cash_C : UEmployeeTask` (`/Game/Blueprints/AI/Humans/Employees/Employee_Cash`) | BP | The cashier employee (not traced). Bytecode: `GSSFunctionLibrary:CanAssistant`, `InteractableActor:GetCurrentUser`, `TaskBase:StartAssistant` on the customer, `CashShop:AddItemToGroup`, `CashShop:FinishCashGame` |
| `Employee_RestockShelves_C` (`/Game/Blueprints/AI/Humans/Employees/`) | BP | The restocking employee. Bytecode: `Shelf:bIsShelfBelowRestockCapacity`, `GetAmountOfProductsToRestock`, `SortProductsByShelfPriorities`, then `InventoryComponent:RemoveSoftItem` (warehouse) and `Shelf:AddProduct` |
| `TakeProduct_Base_C` (`/Game/Blueprints/AI/Humans/Task/`) | BP AI task | A customer shopping: `Shelf:RemoveProduct`, then `InventoryComponent:AddSoftItem` into the customer's `ItemInventory` (the later basket) |
| `UVIPSubsystem:IsVIPBonusActive`, `UStatKeeper:AddValue(EGSS_Stat, Value)`, `AQuestChallengeManager:StatUpdated` | native | Pay-out bonus check, stats and achievements touched at payment |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AShelf.ItemInventory` / `AShelf.Products` | inventory, `TArray<FProductsStruct>` | What is on a shelf and how much | `AddProduct`, `RemoveProduct` (customers taking, see `customers.md`), hand placement |
| `AShelf.RestockThreshold`, `bAutoRestock`, `RestockingData`, `bUnderRestocking` | float, bool, array | Employee restock settings | settings UI, employee restock |
| `AGSSPlayerState.ItemInventory` (confirmed at runtime) | `Slots` (`FSlotStruct`), `CurrentCapacity` | **Warehouse stock.** Per player, like the wallet, so co-op keeps one shared copy on the host (`game/shop/WarehouseShare`) | `RemoveSoftItem`, `AddSoftItem` (deliveries) |
| `AGSSGameState.ProductsInventory` | inventory | Another stock inventory *(role unknown; maybe the station total)* | ? |
| `AGSSPlayerState.ItemInventory` (0x320) `.money` (0x134) | float | **The player's wallet** *(hypothesis: `AddMoney` writes here)*. On a client this is that client's own player state | `AddMoney`, `SubtractMoney` |
| `AGSSGameState.CashMoney` (0xA44) | float | Total earned at the register (stat, like `FuelEarnedMoney`) *(hypothesis)* | `AddCashMoney` |
| `URenownPopularity.RenownProgress`, `RenownLevel` | int32 | Station popularity (happy/angry); `AGSSGameState.HappyAmount` / `PopularityLevel` are legacy and stay 0 and 1 | `UpdateHappyAngry` |
| `ACashShop.bMinigameActive` (0x5F8), `CashTaskState` (0x5F0, `ETaskResult`), `MinigameTime` (0x5F4) | bool, enum, float | Minigame running, its result, its time | start / `OnProductHandled` / end |
| `CashShop_BP_C.StartedMiniGameCharacter` (0x970) | `AAICharacterBase*` | The customer being served | minigame start |
| `UTaskBase.Assistant` (0x40) on the customer's `GoToCash_C` | `ACharacter*` | **The player serving this customer**: the game's own register lock | `StartAssistant` / `StopAssistant` |
| `ACashShop.ProductsToScan` (0x670) / `ProductsOnBelt` (0x680) / `ProductsAlreadyScanned` (0x690) | `TArray<FCashShopProduct{ProductClass, ItemAmount, ItemsScannedSuccessfully}>` | **The basket**, split by `EProductCashShopState` (`TO_SCAN`, `ON_BELT`, `SCANNED`) | `PutProductByCustomer`, belt spawn, scan (`AddItemToGroup` / `RemoveItemFromGroup`) |
| `ACashShop.SpawnedActors` (0x818), `ItemsToScan` (0x828), `ProductsInBag` (0x808), `ItemBeingHeld` (0x720), `bHoldingItem` (0x709) | actor arrays / ptr / bool | The belt product actors and the one in the player's hand | spawn, grab, end of minigame |
| `ACashShop.CurrentMinigameProducts` (0x798), `CurrentMinigameScannedProducts` (0x7A4), `CurrentMinigameFailedProducts` (0x7A8), `StrikeCounter` (0x780), `AverageTimes` (0x7B8) | int32, array | Per-checkout counters. A fail resets the strike *(hypothesis)* | `OnProductHandled` |
| `ACashShop.TotalMinigame{Products,ScannedProducts,FailedProducts}` (0x7AC-0x7B4) | int32 | Totals since load (no save field). Products grows in `ShowProducts`, scanned and failed on each scan | `ShowProducts`, scan |
| `ACashShop.CurrentDurability` (0x79C), `MaxDurability` (0x7A0), `BlockCashWhenReachThisDurability` (0x728) | float | Register dirt. Drops while scanning and is cleaned with the sponge (RMB). Too dirty blocks the register *(hypothesis)* | `DurabilityUpdate`, `EnableSponge` |
| `ACashShop.CurBeltTimeToSpawnNextItem` (0x668), `Min/MaxBeltTimeToSpawnNextItem` (0x618/0x61C) | float | Belt spawn timer. **Probably random** in [min, max] | tick while the belt runs |
| `ACashShop.bCustomerWaitingToBeServed` (0x6C8), `QueuePoints` (0x6D0) | bool, array | Queue state (see `customers.md`) | `AddToQueue`, `SetCustomerWaitingToBeServed` |

## Flow

Trace `2026-12-01_shelf-restock_warehouse-and-hand.log`. The shelf is `SmallStandFood_lvl1_C_2147480486`. That's a **runtime object name**: shelves are spawned from the save, so their names won't match across machines.

**A. Taking a product out of the warehouse by hand (0.75-3.75 s)**
1. (0.750) Tool radial menu: `PlayerCharacter_BP:HandleOpeningOfToolMenu`, then `GSS_NewHud:ToggleRadialMenu`.
2. (1.184) `SpawnTool`, then `Inventory_Rework_C` opens, showing the warehouse (`Storage_button_WAREHOUSE`).
3. (3.750) Clicking a product: `Empty_InventoryItem_WBP_C:EventOnClicked`, then `SpawnDroppedItem`, then:
   - `Food_1_C:ReceiveBeginPlay` (a **new product actor is spawned**)
   - `Product:PickUpProduct(Pawn)` (N), then `UpdateHandleActor` / `OnHandleActorUpdated` (now held)
   - `GSSFunctionLibrary:RemoveFromSpecifiedPlayerInventory` (N), then the warehouse `OnInventoryUpdated`, then `MagazineShelf_C:RefreshShelvs` on both racks.

**B. Putting the held product on a shelf (5.817 s)**
1. `Action_LPM_Pressed`, then `Item:UseItem` (on the held `Food_1`), then `ForceTraceLine`, then `00_Stand_C:SimpleInteraction`, then `Item:SimpleInteraction` (N).
2. Then `OnHandleActorUpdated` (hands empty), then `Food_1_C:ReceiveDestroyed`. **The actor is destroyed.**
3. **No `Shelf:AddProduct` call is visible.** The shelf count must change inside native `SimpleInteraction` without going through a UFunction. To detect it: post-hook `Item:SimpleInteraction` on an `AShelf`, then diff `GetItemAmount` or `Products`.

**C. Restocking from the warehouse via the toolbar (8.351-11.55 s)**
1. (8.351) Empty-handed `00_Stand_C:SimpleInteraction`, then `ShelveToolBar_C:Construct`, then `SetupRestocking`, then `UnlockRestockTab` (`QuestSubsystem:HasQuestBeenCompleted`), then `Refresh`, then `FindAvailableItems` / `CreateItemSlots` (`GSSFunctionLibrary:SortItemsByQuantity`, `Shelf:GetItemAmount` / `GetShelfCapacity` / `GetProductCapacity`). `SetPreventCharacterMovement` locks the player in place.
2. (10.784) `Place5`, then `InventorySlot_C:TryToPutItems`, then `CalculateItemsToPut`, then `PutItems`, then:
   - **`Shelf:AddProduct(ItemClass, Amount)`** (N)
   - **`InventoryComponent:RemoveSoftItem(ItemSoftClass, Quantity)`** (N, on the warehouse), then `MagazineShelf_C:RefreshShelvs`.
3. (11.550) `PlaceAll`: the same pair, then `ShelveToolBar_C:Escape` closes the UI.

The trace also shows a customer `GoToCash_C:StartTask` + `InteractableActor:AddToQueue` (5.583) and one customer leaving (7.300). These are covered in `customers.md`.

**D. Register checkout** (trace `2026-12-01_register-checkout.log`, register `CashShop_BP_2`, three customers)

Native-to-native calls (`MiniGameStart`, `SpawnItemOnBelt`, `ScanProduct`, `MiniGameFinish`) don't show in the trace. Only UFunctions invoked through the script VM appear.

1. **Customer arrives** (25.835, customer `Customer_NBM_FE_32`). `BTT_MoveTo` succeeds, then `GoToCash_C:StartTask`, then `InteractableActor:AddToQueue`, then **`CashShop:PutProductByCustomer(AICharacter)`**, then `CashShop:ShowProducts`. Products are not dropped by the customer as actors. This call fills the basket arrays (`ProductsToScan`) *(hypothesis)*. Queued customers re-run `GoToCash_C:StartTask`, then `AddToQueue` every ~8 s (0.850, 8.851, 16.851, ...).
2. **Player uses the register** (0.817, 26.035, 46.052). `Action_LPM_Pressed`, then `ForceTraceLine`, then `CashShop_BP_C:SimpleInteraction`, then `InteractableActor:GetCurrentUser` x2, then **`TaskBase:StartAssistant`** on that customer's `GoToCash_C`, then `Item:SimpleInteraction` (N, starts the minigame), then `UI_UpdateProductCounters`, `UI_UpdateStrike`, `UI_UpdateAverageTime`, `UI_ShowTutorial`, `PlayerCharacter_BP:K2_OnEndViewTarget` (the camera moves to `MinigameCamera`). Starting the next customer also runs `TaskBase:FinishEndTask` on the previous one.
   - Clicking with no customer at the counter (23.768-25.401): `SimpleInteraction`, then `ShowInteractionAlertMessage` (`AllertMessage_C`) only.
3. **Belt on/off** (2.733, 5.869, 7.767, ... 11 times). The `Minigame_SpecialAction_01` key, then `ConveyorBeltComponent:SetConveyorActivity`, then `CashShop:ConveyorActivated`, then `OnCashSpeedChanged`.
4. **Products spawn on the belt** while it runs, one every ~0.92-1.17 s (customer 2: 27.785, 28.768, 29.934, 31.102, ...). `Food_5_C:ReceiveBeginPlay` / `SoftDrink_5_C:ReceiveBeginPlay` (and the other `Food_*` / `SoftDrink_*` classes) with **new actor names**, then `Product:HandleLanding` as they fall onto the belt. This is native `SpawnItemOnBelt` on the belt timer *(hypothesis)*. One actor per unit: customer 1 had 5, customer 2 had 11, customer 3 had 6.
5. **Scanning one product** (e.g. 8.918-9.984). LMB press, then `CashShop:SetHoldingItem`, then `CashShop_BP_C:OnHandleItem` + `DurabilityUpdate` (grab). LMB release, then `SetHoldingItem`, then `CashShop:ResetScanner`. When the product lands, **`CashShop:OnProductHandled(bSuccess)`**, then `UI_UpdateStrike`, `UI_ScanSuccess`, `UI_UpdateProductCounters` (`GetMinigameScannedProductCount`, `CountProductsRemaining`).
6. **Failed product** (34.785, 35.818, 37.685, 40.002, 40.869). The same `OnProductHandled`, plus `UI_UpdateStrike`, then `UI_ProductFail(WorldLocation)`, then `Cashing_Minigame_C:PlayProductFailX`. The product still counts as handled ("items left" goes down). Judging by the `FailBoxArea*` / `SuccessBoxArea` boxes, a fail means it landed outside the bagging area (dropped or thrown off) *(hypothesis)*. The failed `Food_5_C_2147468466` was destroyed at once (40.869).
7. RMB (17.951-21.468): `CashShop:CameraControl` + `CashShop_BP_C:OnSpongeEnabled` (sponge cleaning, `DurabilityUpdate` every frame). On release: `Item:AlternativeInteraction`. Local only.
8. **End and payment.** The minigame ends either natively after the last product (41.885, 59.319) or when the player presses F (21.534: `CashShop:CancelMinigame`). Order inside the same frame:
   1. `ShowTabHolder`, `OnCashSpeedChanged`, `UI_UpdateAverageTime`, `PlayerCharacter_BP:K2_OnBecomeViewTarget` (camera back).
   2. **All remaining belt product actors are destroyed** (`Food_5_C:ReceiveDestroyed` and the other `Food_*` classes, 4-5 per checkout). `SoftDrink_*` destroys aren't logged because those BPs have no `ReceiveDestroyed`.
   3. `UI_EndOfMinigameNotification(MoneyEarned, bIsStrike, TotalProducts, SuccessProducts, AverageTimePerProduct, TipMoney)`.
   4. On a perfect run only (59.319): `GSSFunctionLibrary:GetStatKeeper`, then `StatKeeper:AddValue`, then `QuestChallengeManager:StatUpdated`, then `AchievementManager_BP_C:WriteAchievementToOnlineSubsystem`.
   5. **`AIHumanBase_BP_C:OnFinishedTask`** (on the customer), then **`Task Result(TaskClass, RenownReason, TaskResult, money, Instigator)`**, then `GSSFunctionLibrary:GetGSSPlayerState`, then **`GSSPlayerState:AddMoney`** (then `Money_Widget_WBP_C:MoneyUpdate`, `QuestChallengeManager:StatUpdated`), then `VIPSubsystem:IsVIPBonusActive` x2, then `NPC_MONEY_WIDGET_C` (the floating "+$"), then **`GSSGameState:AddCashMoney`**, then (success only: `StatKeeper:AddValue`), then **`GSSGameState:UpdateHappyAngry`**, then `Happy_Widget_C:OnHappyAngryUpdated` (Plus or Minus animation).
   6. `GoToCash_C:FinishBeginTask`, then `TaskBase:FinishBeginTask`, then `CashShop:OnBeginFinishTaskAICharacter(Task, TaskResult, Reason)`, then `TaskBase:SetShouldFinishOnGameLoad`, then `GoToCash_C:OnTaskSuccess` or `OnTaskFailure` (customer dialogue).
   7. ~2.5 s later: `GoToCash_C:OnAnimEnd`, then `TaskBase:FinishEndTask`, then the next customer's `GoToCash_C:StartTask`, then `AddToQueue`. The served customer gets a `GoToHome_C` task.
9. **Outcomes seen:**

| Customer (task) | Products | Fails | End | Result | Popularity |
|---|---|---|---|---|---|
| `Customer_ma_Jacket01_v01` (`GoToCash_C_2147476457`) | 5 (3 scanned) | 0 | F / `CancelMinigame` at 21.534 | `OnTaskFailure` | Minus |
| `Customer_NBM_FE_32` (`..._2147475993`) | 11 | 5 | last product, 41.885 | `OnTaskFailure` | Minus |
| `Customer_NBM_Ma_12` (`..._2147475162`) | 6 | 0 | last product, 59.319 | `OnTaskSuccess` + stats | Plus |

**Money was paid in all three cases here**, even on failure or cancel (`AddMoney` + `AddCashMoney` ran every time; the amounts aren't in the trace). The abandoned checkout in `customer-visit-angry.log` (105.054) is different: no `AddMoney`, only `AddCashMoney`, which fits `Task Result` skipping `AddMoney` when `money` is 0 (`money.md`). So a cancel pays for what was already scanned, if anything *(hypothesis)*. The task result only sets the popularity direction *(hypothesis: a fail or cancel, then `TaskFalse`, then angry)*. No shelf, warehouse or `UAddMoneyGameAction` call appears during checkout.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `Shelf:GetItemAmount` on every registered shelf | poll | **Shipped** (`ShelfShare`): read twice a second; catches the toolbar, hand placement, customers and employees alike |
| Warehouse `UInventoryComponent.Slots` (`AGSSPlayerState.ItemInventory`) | poll | **Shipped** (`WarehouseShare`, `orders.md`) |
| `InventorySlot_C:PutItems` (S) | n/a | Toolbar restock. Not hooked: the shelf and warehouse polls see its `Shelf:AddProduct` and `InventoryComponent:RemoveSoftItem` |
| `00_Stand_C:SimpleInteraction` (S) | post | Hand take or place. Stock syncs by the poll; the spawned or destroyed product actor is `interaction.md`'s |
| `Empty_InventoryItem_WBP_C:SpawnDroppedItem` (S) | post | Warehouse take by hand: spawns a product into the hand (`Product:PickUpProduct`) and calls `GSSFunctionLibrary:RemoveFromSpecifiedPlayerInventory`. Stock syncs by the poll |
| `ShelveToolBar_C` writes to `Shelf.RestockThreshold`, `ProductRestockFilling`, `bAutoRestock`, `RestockingData` (via `Shelf:ChangeShelfRestockThreshold`, `Shelf:ChangeProductRestockValue`) | post | Restock settings: field mirror candidates, host-owned |
| `CashShop_BP_C:SimpleInteraction` (S) | block | **Shipped** (`StationLocks`): skipped while another player holds the register; on a client it also starts the checkout of a staged host customer |
| `CashShop_BP_C:CanBeInteractable`, then `GSSFunctionLibrary:HasAllowPlayerAndCustomer` (N) | post | **Shipped**: return forced to true while a register holds a host customer on a client |
| `TaskBase:StartAssistant` / `StopAssistant` on `GoToCash_C` (N) | call (host) | **Shipped** (`CheckoutHost`, protocol 26): the host calls them with a client's puppet while that client checks the customer out (the Serve action). The customer's `Assistant` is read by `CustomerTaskRead` (protocol 17); `assistant_of` tells the host player, an employee and a puppet apart |
| `AInteractableActor:GetCurrentUser` on each register (N) | poll | **Shipped** (`CheckoutHost`): the customer at the head of the queue; sends `CheckoutBasket` when it changes |
| `AIHumanBase_BP_C:Task Result` (S) | block | **Shipped** (`RemoteCheckout`): on a replica the call is skipped and `TaskResult` / `money` go to the host as `CheckoutResult` |
| `GSSPlayerState:AddMoney` / `SubtractMoney` (N) | n/a | Wallet: shared by `MoneyShare` polling (`money.md`) |
| `GSSGameState:AddCashMoney`, `UpdateHappyAngry` (N) | n/a | Station stats and popularity: run on the host when it settles `CheckoutResult` (`OnFinishedTask`) |
| `UTrafficManagerSubsystem:SetFuelSellPrice` (N) | post | The only price setter in the game (`fuel.md`). Product prices have none, see "Prices" |
| `ConveyorBeltComponent:SetConveyorActivity`, `CashShop:SetHoldingItem`, `CameraControl`, `OnSpongeEnabled` | n/a | Local minigame input. Not synced |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Shelf contents | **host** | **Shipped:** report deltas (`ShelfDelta`), apply `ShelfStock` / `ShelfContents` |
| Warehouse stock (shared by all players) | **host** | **Shipped:** report deltas, apply the host's stock (`WarehouseShare`) |
| Carried product actor (shelf or warehouse take) | the carrying player, ids from the host by spawn sync (`interaction.md`) | Other players see a puppet-held copy |
| Shelf restock settings (`RestockThreshold`, `ProductRestockFilling`, `bAutoRestock`, `RestockingData`) | **host** | Field mirror: the host's values win; a client's toolbar change is forwarded to the host (call forwarding on `Shelf:ChangeShelfRestockThreshold` / `ChangeProductRestockValue`) or reported as a field change |
| Who operates the register (one at a time) | **host** lock table | **Shipped** (`StationLocks`) |
| Which customer is served and their basket | **host** (customers are host-only) | **Shipped:** stage the host customer as a replica in the local queue and fill the basket from `CheckoutBasket` |
| The host customer while a client serves it | **host** | Planned: the host calls `TaskBase:StartAssistant` on its `GoToCash_C` when a client claims the register for it, so the host's game treats it as being served (see "Host side of a client checkout") |
| Belt spawn timing, product physics, scan success or fail | **the serving player's machine** (local minigame) | Run the minigame locally. Watchers get a look-only copy of the counter (`CheckoutWatch`, below) |
| Checkout result (`TaskResult`, money) | serving machine computes it with the game's own minigame; **host applies** it (`OnFinishedTask`, then `FinishBeginTask`) | **Shipped:** send `CheckoutResult` (money 0 to 100000, `docs/protocol.md`); never pay locally |
| Wallet, station stats, popularity | **host** | `money.md`, `customers.md` |
| Product sell prices | nobody: fixed per product class (see "Prices") | Nothing |
| Fuel sell price | **host** (`fuel.md`) | Forward the change; apply the host's price |
| Register durability or dirt | **host**; the serving machine wears or cleans it in its own game | **Shipped:** `maintenance.md`, "Implemented: register wear" |
| Cashier and restocking employees | **host** (workers are host-only, `workers.md`) | Nothing; their shelf, warehouse and money effects arrive through the shipped syncs |

## Sync design (draft)

### Implemented: shared shelf contents (protocol 5, `game/shop/ShelfShare`)

Customers still run on every machine, so shelves are shared the same way as the wallet: by watching them, not by blocking the restock UI.
- **Which shelves:** every shelf the entity registry knows. The host registers all `AShelf` actors at session start and rescans every 2 s for ones that stream in later (`docs/protocol.md`, "Entities").
- **Reading:** twice a second each side reads its shelves. The product classes come from `AShelf.Products` (an array of `{UClass*, ISM}`) plus every product it last saw there; each count comes from `Shelf:GetItemAmount(ItemToCheck)`. `core::StockSync` turns readings into per-product changes, so it catches the restock toolbar, hand placement and customers taking items alike.
- **Client:** sends each change as `ShelfDelta` (type 52: shelf `netId`, product class path, `i32 delta`).
- **Host:** applies each delta with `Shelf:AddProduct` / `RemoveProduct`, then broadcasts the real count as `ShelfStock` (type 51). The shelf clamps at capacity and zero, so the broadcast count corrects the client; the target is clamped to [0, 2^31-1] first. When a delta can't be applied (product class not loaded on the host, a count that can't be read or set), the host sends the sender its own count as `ShelfStock`, or `ShelfContents` if it has no reading of that shelf yet, so the client snaps back; a product class the host can't load counts as 0. A delta for a shelf the host doesn't have is logged once and dropped. The host's own changes go out as `ShelfStock` too.
- **Join:** the host sends each shelf's full contents as `ShelfContents` (type 50). The client sets its shelf to exactly that, removing anything not listed. A shelf registered after players joined gets its `ShelfContents` broadcast on the host's first reading.
- **Client receiving:** it first reports any change of its own since the last poll, then sets counts with `AddProduct` / `RemoveProduct`. A host update is applied on the next tick for that shelf alone, and that tick's regular reading skips it. Updates wait while the shelf's entity isn't resolved yet or a product class isn't loaded on the client (logged once per class), and retry on the twice-a-second reading.
- `[Sharing] ShareShelves` (default on) turns it off.

Not covered yet:
- **The warehouse** is shared separately, by `game/shop/WarehouseShare` (protocol 7, see `orders.md`). Restocking from the toolbar changes both the shelf and the warehouse, and each syncs on its own.
- Shelves built during a session are registered by the host's rescan, but building isn't synced, so a client has no matching shelf and the id stays unresolved.

### Implemented: remote checkout (protocol 18, `game/shop/checkout/`)

- **Host:** polls each register's `GetCurrentUser` twice a second. When the customer it serves next changes, it sends `CheckoutBasket {register, customer, items}`, plus one per register to joining players. The products come from the customer's `ItemInventory` (filled while shopping); if that is empty, from the register's `CashBasket` inventory or `ProductsToScan`. A first test read `ProductsToScan` right after `PutProductByCustomer` and found it empty, and hooking that call missed customers already at the counter when the session started.
- **Client registers after joining:** the client's own customers are removed when it joins, but a register whose customer was removed kept `bCustomerWaitingToBeServed` with an empty queue. The client calls `ResetQueue` and clears the flag on its registers once they are matched to the host's.
- **Client:** with replicas shown, the replica becomes a queued customer of the client's own register, the way `GoToCash_C:StartTask` sets up a real one: a `GoToCash_C` object spawned with `GameplayStatics:SpawnObject` (outer: the replica), its `AICharacterBase` and target set, the replica's `CurrentActiveTask` and `TargetActor` pointed at it and the register, the basket added to the replica's `ItemInventory` (`CleanInventory`, `AddSoftItem`), then `AddToQueue`. The client writes the basket itself: it empties `ProductsToScan` / `ProductsOnBelt` / `ProductsAlreadyScanned` and the `CurrentMinigame*` counters, fills `ProductsToScan` with `{class, amount, 0}` entries (growing the array with the engine's `GMalloc`) and sets `CurrentMinigameProducts`. The player then clicks the register as usual and the game's checkout runs. Starting a checkout on an empty basket crashed the client once, so the use check is only overridden while `ProductsToScan` has entries.
- **What the natives do** (read from the shipping exe's disassembly, file addresses for build 22000268):
  - `PutProductByCustomer` (0x141336060) only sets `bCustomerWaitingToBeServed` and fires the queue UI events when the customer is the current user; it never moves products, which is why it "took nothing" from a replica.
  - `ShowProducts` (0x14133f860) is what fills the basket: it merges the customer's `ItemInventory` into `ProductsToScan` (skipping classes that aren't loaded) and sets `CurrentMinigameProducts` to what is on the belt plus what is left to scan. The client used to write the basket and then call it, which doubled every line (16 products for an 8-item basket); it no longer calls it. The game also reruns `GoToCash_C:StartTask` for queued customers every 8 s, so the client skips `StartTask` on replica tasks.
  - `GetCurrentUser` is the head of the register's queue (`Waypoints[0].Character`). The register's `SimpleInteraction` override starts the minigame when it isn't running, a customer waits and there is a current user; `MiniGameStart` needs no AI controller.
  - Belt spawning runs in `ACashShop::Tick` while the belt is on (`bTimerStarted`): it takes a line of `ProductsToScan` and calls `SpawnItemOnBelt(class, GetCurrentUser())`, which sets the product's `OwnerCharacter` to that customer.
  - **A scan only counts if the product's `OwnerCharacter` is still `GetCurrentUser()`** (`ScanProduct`, and the scoring in `VerifyItemsInBoxArea`). Taking the replica out of the queue mid-checkout therefore makes every scan fail, and `FinishCashGame` can't pay. The client used to do exactly that when the host customer's task changed (for example when it ran out of patience), so a replica whose host customer moves on, or a new basket for that register, now waits until the checkout ends.
  - A second test showed the queue's first slot (`Waypoints[0].AICharacterBase`, `FWayPoint` is `{AICharacterBase, ArrowComponent}`) empty right after the click, with no `LeaveQueue` from the mod: the belt spawned products owned by nobody, nothing scanned, and F didn't end the checkout. A third test logged all 14 slots empty at the start of each checkout, with the replica unchanged and still holding its `GoToCash_C` task for that register, so native code clears the slot (which call is not known). A 2026-12-02 test found the queue empty about 20 s after staging, before any click, so the click had no current user and did nothing; what empties it is not known. While a host customer is staged (until its result is sent) the client now puts the live replica back in that slot every frame, gives it its register task again if it lost it, and points the belt products' `OwnerCharacter` at it. The first repair per checkout logs the queue, whether the replica was respawned, and its task and target.
  - While a host customer is queued at a register, the client logs the checkout state whenever it changes (current user, belt running, how many belt products the current user owns).
- **Host basket source:** the register's `ProductsToScan` (what `PutProductByCustomer` put there when the customer reached the counter), else after 15 s the customer's `ItemInventory`. The two agreed (8 items each). Because the host never runs the checkout of a customer a client served, its `ProductsToScan` kept that customer's products and the next customer was sent the same basket; the host now empties the register's basket after settling a client's checkout.
- **Leftovers from the client's own customers:** both games load the same save, so the client's removed customer had already put an identical basket on the client's register. The first remote checkout only worked because of that leftover. On joining, the client now empties its registers' baskets along with their queues.
- **The use check:** with a replica queued, clicking showed "You can't use it right now" and `SimpleInteraction` never ran. `CashShop_BP_C:CanBeInteractable` calls `GSSFunctionLibrary:HasAllowPlayerAndCustomer(register)` (native, returns bool), which refuses the replica (no AI controller, hypothesis). While a register holding a host customer runs `CanBeInteractable`, a native post hook makes that call return true (`HookCall::set_return`, from UE4SS's `RESULT_DECL`).
- **End:** the minigame calls the customer's `OnFinishedTask`, then `Task Result`. On a replica that call is skipped (a replica never pays locally) and its `TaskResult` and `money` go to the host as `CheckoutResult`.
- **Host payout:** if the customer still has its `GoToCash_C` task at that register and the host isn't serving it, the host calls `OnFinishedTask(GoToCash_C, SHOP_CUSTOMER_SERVED, result, money)` on it, which pays into the shared wallet and changes popularity, then `FinishBeginTask(result)` on its task, so it reacts and leaves like after a local checkout.
- **Cleanup:** when the host customer's task moves on (after the checkout, if one is running), or it despawns, or the session ends, the client calls `LeaveQueue` on its register, empties the replica's inventory and clears its task.
- **Not yet:** pumps. Untested in game: whether the native minigame accepts a replica with a spawned task, and what the game does with the replica after its fake task ends.

### Implemented: watching other players' checkouts (`CheckoutEvent` 244, `CheckoutItems` 245, `game/shop/checkout/CheckoutWatch`)

Before this, other players only saw the customer wait, then pay and leave. Now the player running a register streams its counter, the host relays it, and everyone else follows it item by item. Nothing on the watching side pays, counts stock or touches its own register's basket or minigame.
- **Sender (any machine whose register has `bMinigameActive`):** ten times a second `WatchReads` reads that register: the counters `CurrentMinigameProducts` / `CurrentMinigameScannedProducts` / `CurrentMinigameFailedProducts`, and every product actor in `SpawnedActors`, `ItemsToScan`, `ProductsInBag` and `ItemBeingHeld`, each with its class, scale and world pose (flags: in hand, bagged, hidden). `core::CheckoutFeed` gives each actor a slot and turns the readings into events: `Begin`, `ItemAdded` (slot, class path, scale), `ItemGone` (failed when the failed counter rose in the same reading, since the game destroys a failed product at once), `Counters`, `End` (the minigame stopped; the game destroys every product left). Poses of products that moved go out unreliably as `CheckoutItems`, each again once a second while still. Every 5 s `Begin` and every product are sent again, so a player who joins mid-checkout sees it from then on.
- **Host:** shows the stream and relays it to everyone but the sender with `sender` set (as `NozzlePose` does). Its own checkout goes to everyone.
- **Watchers (`core::CheckoutView`, `BeltCopies`):** spawn each product from its class at the first pose heard, then turn off physics and collision (`set_remote_controlled`), call `SetAllowInteraction(false)` and set the sender's scale; every frame the copy is placed at the interpolated pose (0.15 s behind). A product that leaves is destroyed, and `End`, the player leaving, the session ending or 8 s without a word clear that player's copies. The player's name tag gets a second line within 20 m: `Checkout: 3 of 11 scanned, 1 missed`. While the checkout runs the puppet stands at the register's worker spot and faces the register (no scanning animation; the pose isn't reachable yet). The spot is the arrow in `AInteractableActor.EmployeeeWayPoint` (0x3C0, `FWayPoint {AICharacterBase, ArrowComponent}`), where `Employee_Cash_C` sends a hired cashier; only x and y are taken, and a spot more than 4 m from the register is ignored. When the checkout ends the puppet goes back to the player's real position.
- **Belt (`BeltMotion`):** the sender's counters carry `belt`, read from `CashShop_BP_C.SpeedMaterial > 0`. Shift broadcasts `AGSSPlayerCharacter.OnPlayerMinigameAction01`, which `ACashShop::SetMinigameActive(true)` binds to `UConveyorBeltComponent:SetConveyorActivity` (sets a native bool at +0x480 that the component's tick uses to push overlapping bodies) and `ACashShop:ConveyorActivated`. The latter calls `OnCashSpeedChanged(PushForce / PushForceMax)` or `(0)`, plays `BeltStartRepeatSound` or `BeltStopSound` on `BeltAudioComponent` when `AGSSGameState.bCashRegisterSoundActive` is on, and sets `bTimerStarted`. The end of a checkout stops the belt natively, without `ConveyorActivated`, but still through `OnCashSpeedChanged(0)`, so `SpeedMaterial` is the one signal that covers both. The scroll is the Blueprint tick adding `SpeedMaterial` to the global material parameter `Outline_PC.CashRegister_V` each frame. A watcher calls only `OnCashSpeedChanged` and the audio component's `SetSound`/`Play`/`Stop`: `ConveyorActivated` would set `bTimerStarted` and run the minigame's tick (spawning from `ProductsToScan`). As the scroll parameter is shared by every register, a watcher in its own checkout doesn't run anyone else's belt. Read from disassembly; not traced.
- **Logs** (`[GSSCoop/watch]`): sender `sharing this checkout at CashShop_BP_2 with the other players (N products)` and `the checkout at ... ended: ...`; watcher `player N started a checkout at ...` and `player N finished the checkout at ...: ...`. Per product with `ExtraLogging=checkout`: `sent Food_5_C on the belt as slot K`, `player N: Food_5_C on the belt (slot K)`, `player N: slot K failed`.
- Off when `ShowOtherPlayers` is off. *Untested in game.* Open: whether the counter's arrays hold every product (a product the arrays miss isn't shown), and whether an autosave during a watched checkout keeps the look-only copies as loose products (they live only while the checkout runs).

### Implemented: register totals (protocol 36, `game/shop/checkout/RegisterTotalsShare`, `CashTotals`, `core/sync/RegisterTotalsSync`)

The minigame's bottom left shows "scanned / products" (`Cashing_Minigame_C:UpdateTotalTexts(TotalProducts, TotalSuccess)`) and the average scan time a product. Each machine counted its own: in Joel's test (2026-12-10) the host showed 0 / 27 and the client 20 / 8.
- **What the natives do** (disassembly, build 22000268): `ShowProducts` adds the basket to `TotalMinigameProducts` (0x14133fa3c). A good scan increments `TotalMinigameScannedProducts` and `CurrentMinigameScannedProducts` and a missed one `TotalMinigameFailedProducts` (0x141332024 to 0x141332035). The end of a checkout appends one entry to `AverageTimes`: `MinigameTime` over the products, plus a penalty per failed product (0x14133ca25 to 0x14133cac7). So the host counts the products of every customer that reaches its counter, while a client, which writes the basket of a host customer itself, counts only the scans.
- **Host:** polls every register's three totals and `AverageTimes` 5 times a second and broadcasts `RegisterTotals` (the counters, the number of checkouts and their average) on change; joiners get one per register.
- **Client:** the same poll. What its own game added since the last reading goes to the host as `RegisterCounted` (the counter deltas and each new checkout time). Once its game has added nothing for 1 s and the host's totals differ, it writes them, with `AverageTimes` refilled as that many entries of the average (the engine's allocator grows it), and the written values become its new baseline.
- **Host, on a report:** adds the deltas and appends the times to its own register.
- **Redraw:** after a write, if the minigame is open on that register, `UI_UpdateProductCounters` and `UI_UpdateAverageTime` are called so its text reads the new totals.
- **Logs** (`[GSSCoop/checkout]`): host `register N (...) totals: S of P scanned, F missed, K checkout(s) at X s a product; the players get these` and `player N counted at register N (...): +S scanned, ...; added here and sent to everyone` (once per player and register); client `register N (...) set to the host's totals: ... (had S of P)` once per register. Per message with `ExtraLogging=checkout`.
- Untested: whether `UI_UpdateProductCounters` and `UI_UpdateAverageTime` redraw the totals text while the minigame is open (otherwise the new totals show the next time it opens), and whether the game's average is the mean of `AverageTimes`.

### Implemented: register lock (protocol 6, `game/shop/StationLocks`)

- Each side watches its registered registers (`ACashShop.bMinigameActive`). When the local player starts the checkout minigame, the register is claimed on the host (`LockClaim`). When it ends, the register is released.
- The host keeps the lock table (first claim wins) and broadcasts `LockState`.
- `CashShop_BP_C:SimpleInteraction` is skipped (ADR 0002) for anyone else while the register is held. The skip is logged once ("... is in use by player N"); there is no in-game message.
- `[Sharing] OnePlayerPerStation` (default on) turns it off.
- The car wash pistol uses the same table: the station (`CarWashStation`) is the entity and `CarWashPistol.bIsPickedUp` is the use (`maintenance.md`, "Implemented: car wash look and pistol lock").
- A client serving a *host* customer is handled by remote checkout above (`CheckoutResult`, `Task Result` skipped on the replica).
- The host's own copy of that customer is marked as served while a client runs the checkout: see "Host side of a client checkout" below.

### Prices

- **Product sell prices are fixed per product class.** The price comes from the product's data-table row (`FItemStartStruct.Price`, also `AItem.ItemStruct.Price`), read through `AGSSGameState:GetProductSellPrice(ProductName, bSingle)`. Neither header dump has a setter for it (the only sell-price setter is `UTrafficManagerSubsystem:SetFuelSellPrice`), and no Blueprint writes one (in bytecode the price widgets are the fuel price boards). So a player can't change product prices, and there is nothing to sync (hypothesis, from the dumps).
- **Buy prices** (`GSSGameState:GetProductBuyPrice(Curve, DayOffset)`, `FItemStartStruct.ProductBuyPriceCurve`) are curves read at the current day, so they match once the day matches (`time.md`, `orders.md`).
- For "Prices sync" that leaves the fuel sell price only (`fuel.md`).

### Host side of a client checkout (protocol 26)

The host's copy of a customer a client checks out would otherwise get no `TaskBase:StartAssistant`, so the host's game wouldn't treat it as being served.
- **Client (`CheckoutClient`, `core::ServeTracker`):** when its register's minigame starts on a staged host customer, it sends the Serve action (`docs/protocol.md`, "Actions") with `serving=1`. When the minigame ends without a result it sends `serving=0`. A paid checkout sends nothing more: `CheckoutResult` finishes the customer.
- **Host (`CheckoutHost`):** checks the customer is still on its register or pump task at that station, that neither the host player nor an employee is its assistant and no other client claimed it, then calls `StartAssistant(Instaginator)` with that client's puppet (a customer-class character, like `Employee_Cash_C` passes an AI character). Twice a second it puts the puppet back if the game cleared the assistant (logged once per claim, which also answers whether the 8 s `StartTask` restart clears it). On `serving=0`, the player leaving or the session ending it calls `StopAssistant` if the puppet is still the assistant.
- **Tested (2026-12-03, two instances, `gsscoop-host-20261203-002830.log`):** a 30 s checkout of customer 13 was marked as served at 00:29:08.6 and paid 12.32 at 00:29:38.4. No "lost player 2 as its assistant" line in those 30 s, so the 8 s `StartTask` restart does not clear the assistant. Cancelling a checkout (customer 15) is a failed `Task Result` (`TaskFalse`, 0.00), not a minigame that ends without one, so it finishes the customer as failed and sends no stop. Not tried yet: the host player or a cashier employee going for a customer a client is serving.
- Pumps send Serve too (`fuel.md`).
- `CheckoutHost::on_result` ignores a result from a player other than the one holding the customer's claim, a customer no longer on its task at that station, and one whose assistant is the host player or an employee. With no claim (a result can beat its own Serve), it also ignores the result if another player's puppet is the assistant. The sender's own puppet passes. The claim is dropped only once the result is accepted. `CustomerTaskRead` reports a puppet assistant as nobody (`assistant` 0); clients only log that field.

### Still to build

- **Restock settings:** `AShelf.RestockThreshold`, `ProductRestockFilling`, `bAutoRestock`, `RestockingData` (`TArray<FRestockProductData{Product, ProductRestockThreshold}>`). The toolbar changes them through `Shelf:ChangeShelfRestockThreshold` and `Shelf:ChangeProductRestockValue`, and `Shelf:SetRestockingParams` sets all four at once. This fits the field mirror: the host owns the values; a client's change goes to the host by call forwarding.
- **Shelves built during a session** need ids from the host (spawn sync), as above.

## Open questions / next traces

- [x] **Which object owns the warehouse `ItemInventory`?** `AGSSPlayerState.ItemInventory` (logged at runtime by `WarehouseShare`). Per player, so the mod shares it. CoopProbe shows both racks (`MagazineShelf2_5`, `MagazineShelf3`) point at it, and it is the same component as the wallet: money and warehouse stock live in one `UInventoryComponent`.
- [x] **Hand placement (B):** the count lives in `AShelf.ItemInventory` (slot quantities), not `AShelf.Products`. CoopProbe `reads.lua`, two instances on the same level 2 save: taking a can from `BigStandSoftDrinks_lvl1` and putting it back moved its `ItemInventory` total 44 to 43 to 44, and storing one in the warehouse moved the warehouse 37 to 38. `Products` kept the same length throughout, so it describes which product lines a shelf shows, not how many items it holds.
- [x] **Register checkout trace:** done (flow D).
- [x] **Where is the wallet?** `AGSSPlayerState.ItemInventory.money`, confirmed live (`money.md`). Shared by `MoneyShare`.
- [x] **Basket origin:** `ShowProducts` merges the customer's `ItemInventory` into `ProductsToScan` (exe disassembly, remote checkout above). Shopping fills that inventory: `TakeProduct_Base_C` calls `Shelf:RemoveProduct`, then `InventoryComponent:AddSoftItem`.
- [x] **Client-run minigame on a host customer:** shipped as remote checkout (protocol 18): the replica gets a spawned `GoToCash_C`, is queued, and the client writes the basket arrays itself.
- [x] **Cashier employee:** `Employee_Cash_C` calls `GSSFunctionLibrary:CanAssistant`, `GetCurrentUser`, `TaskBase:StartAssistant`, `CashShop:AddItemToGroup` and `CashShop:FinishCashGame`, the same native that ends a player's checkout (hypothesis: so it pays through the customer's `Task Result`). Employees are host-only (`workers.md`); their effects reach clients through the shelf, warehouse and money syncs.
- [x] **Customers taking products:** `TakeProduct_Base_C` (`Shelf:RemoveProduct`). Customers run only on the host now, and `ShelfShare` sends the new counts.
- [x] **Employee auto-restock:** `Employee_RestockShelves_C` takes from the warehouse (`RemoveSoftItem`) and calls `Shelf:AddProduct`; host-only, synced by the polls. Its settings are under "Still to build".
- [x] **Do item boxes still exist?** Not for products. The only `AItemBox` subclasses in play are the truck crate `SupBox_BP_C`, the pallet `LiftBox_C` (`orders.md`) and `ACashShop.CashBasket`.
- [x] **Can players change product prices?** No setter in the dumps (see "Prices").
- [ ] **Trace:** host side of a client checkout (blocks "Host keeps a customer waiting while a client checks it out"). Solo host with CoopProbe: let a customer queue at `CashShop_BP_2`, then from Lua call `TaskBase:StartAssistant` on its `GoToCash_C` with a spawned player character as `Instaginator`, and leave the register alone for 60 s. Watch `GoToCash_C:StartTask` (does the 8 s refresh stop?), `TaskBase:HasAssistant`, `UTaskBase.LeftTime`, `InteractableActor:LeaveQueue`, `AIHumanBase_BP_C:OnFinishedTask`. Then call `OnFinishedTask` and `FinishBeginTask` the way `CheckoutHost` does and check the customer leaves; in a second run call `TaskBase:StopAssistant` instead and check it goes back to waiting. Also check whether clicking the register on the host then starts the minigame for that customer.

### Deferred

- **Money amounts, tips, VIP bonus and the success rule:** the serving machine's own minigame computes `TaskResult` and `money`, and remote checkout forwards them, so co-op needs neither formula. One traced sale: `Task Result(TaskSuccess, money=12.32)`, `AddMoney(PRODUCTS, 12.32)`, `AddCashMoney(12.32)` (`money.md`).
- **RNG in the minigame** (belt interval `Min/MaxBeltTimeToSpawnNextItem`, `FindSpawnTransformForItem`): doesn't matter; watchers copy the sender's poses instead of running the belt.
- **Register durability** (`ACashShop.CurrentDurability`, default 1000; `BlockCashWhenReachThisDurability`, 400): local to the minigame and cleaned with the sponge. No save struct field holds it (hypothesis: not saved).

## Sources

- Traces: `research/traces/2026-12-01_shelf-restock_warehouse-and-hand.log`; `research/traces/2026-12-01_register-checkout.log` (use at 0.817 / 26.035 / 46.052 s, payments at 21.534 / 41.885 / 59.319 s).
- Headers (`research/dumps/build-22000268/CXXHeaderDump/`): `GSS2.hpp` (`AShelf`, `UInventoryComponent`, `UGSSFunctionLibrary`, `AGSSCharacterBase`, `AGSSPlayerState`, `AGSSGameState`, `ACashShop`, `FCashShopProduct`, `UConveyorBeltComponent`, `AInteractableActor`, `UTaskBase`, `UTaskCash`, `UIteractableActorTask`, `AAICharacterBase`, `AProduct`), `GSS2_enums.hpp` (`EStorageType`, `EProductCashShopState`, `ETaskResult`, `EMoneyType`, `ERenown_Reasons`), `00_Stand.hpp`, `MagazineShelf.hpp`, `CashShop_BP.hpp`, `GoToCash.hpp`, `AIHumanBase_BP.hpp`, `Employee_Cash.hpp`
