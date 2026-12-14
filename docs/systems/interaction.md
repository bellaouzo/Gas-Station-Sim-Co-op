# Interaction & held items

> **Status:** syncing. Station locks for the register and the pump ship (`game/shop/StationLocks`, protocol 6). Shop products in hand, dropped and thrown ship (`game/items`, protocol 27), untested with two players; trash and full bags in hand use it too (`maintenance.md`). Tools in hand show in the holder's puppet's right hand as plain meshes, skeletal ones animated, and move while the holder uses them (`game/items/ToolCarry`, message 200); the first two-player test showed them in hand, the broom upside down (now stood on the end its holder sees ahead and below) and no use shown (now added, untested). What each tool does, and what syncs it, is in `tools.md`. Other players' puppets now act out picking up, putting down, throwing, emptying a bin, bagging litter and using doors and machines once each, and loop scanning at a register and fuelling at a pump (`game/players/GestureShare`, message 35, untested). The pallet shows the same way (`orders.md`); bins are mapped but not synced yet. Still open: a long-arc throw into the container, and a CoopProbe read of `AItem.OwnerCharacter` and the item's velocity after release.
> **Sources:** `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log`, `research/traces/2026-12-01_trash-throw-into-container.log`, `research/traces/2026-12-01_trash-bag-empty-bin-throw-container.log`, `research/traces/2026-12-01_probe-reads-shelf-trash-time.log`, `research/traces/2026-12-02_item-drop-throw-litter.log` (GSSTracer, with parameter values), dump builds `research/dumps/build-22000268` and `research/dumps/build-22000268-full` (bytecode).
> **Needed by:** "Item pickup, drop and throw sync".

## Summary

Every hands-on action goes through one interface. The player looks at an actor (`IInteraction:CanBeInteractable` / `DisplayInteractionInfo`), left-clicks it (`SimpleInteraction`), and the actor may become the player's **handle actor** (`AGSSCharacterBase.HandleActor`), meaning what they currently hold or use. Held items are then used (LMB, `UseItem(Throw=False)`) or thrown (RMB, `UseItem(Throw=True)`) and fly as physics props until they rest, maybe in a trash bin. Every other system builds on this, so co-op needs three things from it:
- per-object ownership, so two players can't grab the same item or station,
- held-item display on remote puppets,
- a transform stream for released items and a final resting transform, with outcomes such as "landed in a bin" decided by the host.

## Classes

| Class | Kind | Role |
|---|---|---|
| `IInteraction` (`/Script/GSS2.Interaction`) | native interface | `SimpleInteraction(Pawn, Prim)`, `AlternativeInteraction`, `UseItem(Pawn, bool Throw, float AimingTime)`, `CanBeInteractable`, `DisplayInteractionInfo`, `DisableInteractionInfo`, `ShowTooltip`, `GetInteractiveTransform`, `GetPathPoint` |
| `IInteractionInfo` | native interface | `GetInteractionName` (prompt text) |
| `UInteractionDefines` | native | `GetAxisMappings`, `GetAllInputs`: input mapping helper, no gameplay state |
| `AItem` | native | Base of every interactable: implements the `IInteraction` set plus `SetItemPhysic(bIsSimulatedPhysic)`, `LockItemFromQuest`, `EditItemHandled` |
| `AProduct : AItem` | native | Pickable and throwable prop: `PickUpProduct(Pawn)`, `PickUpProductInternal`, `SetThrowStatus`, `HandleLanding`, `GetProductLanded`, `BeginOverlapOnTrash`, `ActivatePhysicsOnObjectForFewSeconds`, `DeactivatePhysicsOnTimer`, `DestroySelfYolo` |
| `AGasStationProduct : AProduct` | native | Shop goods (`SoftDrink_6_C`, `Food_1_C` and the other `Food_*` / `SoftDrink_*` classes); adds no members |
| `AKeyItem : AItem` | native | Every tool on the tool wheel (see "Tools" below); `KeyItemDescription`, `BindWidget`, `BeginPlayDelayed`, `TutorialCreated` |
| `AItemBox : AItem` | native | Box with its own `UInventoryComponent* InventoryComponent`. The only subclasses in play are the truck crate `SupBox_BP_C`, the carried pallet `LiftBox_C` (`orders.md`) and the register's `CashBasket` |
| `ATrashItemBase : AProduct` | native | Trash: `SphereOverlap`, `bTrashFinalProduct`, `bBeingCleaned`, `TimedDestroyTrash(DestroyDelay)`, `SendGoogleAnalyticsDataAboutTrashClear` |
| `00_TrashItem_C` (`/Game/Blueprints/Items/TrashItems/00_TrashItem`) | BP | Trash base: `SimpleInteraction`, `UseItem`, `ReceiveHit`, `FlyToBag(ABigTrashBag*)`, `OnAiCharacterOverlap`; fields `CanHit`, `StartLocation`, `Trashbag`. Children: `TrashItem_PrologueTrash_C`, `Trash_FinalProduct_C` (full bag, `bTrashFinalProduct`), `Trash_Cup_01_C` and the other `Trash_*` classes |
| `AInteractableActor : AItem` | native | Stations (pump, register...): `GetCurrentUser`, `GetCurrentEmployee`, queue (`Waypoints`, `AddToQueue`, `LeaveQueue`, `ResetQueue`), `AddEmployee`, `bCanEmployeeUse`, `CurrentActorLevel` |
| `AInteractableBuilding : APlaceableActor` | native | Buildings (**not** an `AItem`): `BuildingState`, `bIsBuildingOpen`, `OnCustomerArrived` / `OnCustomerServed` |
| `ATrashBin : AInteractableBuilding` | native | `CurrentCapacity`, `SingleTrashMax`, `MaxCapacity`, `bIsFullTrashBin`; `UpdateTrashBinCapacity(TrashCapacity, IgnoreLimit)`, `UpdateThrowDistance(Product)`, `OnTrashBinCapacityUpdated`, `EmptyTrash` |
| `TrashBin_Base_BP_C`, its children `TrashBinSmall_BP_C` (then `TrashBinSmall_In_C`) and `Container_BP_C` | BP | Bins. Base: `Box` overlap event, `OnOnverlapedActor(Actor)`, fields `Product`, `TrashIn`. Small bin adds `DirtyTrigger`, `SimpleInteraction` (empties into a bag), `EnableCollision`. The big container adds `OverlapingTrash` / `GetOverlapingProducts` and broadcasts `GlobalEventSubsystem.OnTrashContainerTrashAmountChanged` |
| `AGSSCharacterBase` | native | Holds `HandleActor`, the inventories and `SetHandleActor` / `GetHandleActor` (see State) |
| `AGSSPlayerCharacter`, then `PlayerCharacter_BP_C` | native, BP child | Input and tracing: `PlayerTraceLine`, `ReleaseHeldItem`, `ClearHandleActor(bClearConstructorModeLeftovers)`, `GetIsHandleActorEqualBYClass` / `BYSoftClass`, `GetIsHandleActor_Product` / `_KeyItem`, `SpawnPlayerItem`; BP adds `ForceTraceLine`, `Action_LPM_*` / `Action_RPM_*`, `SD Try To Use Item On Human Base`, `SpawnTool`, `HandleOpeningOfToolMenu` |
| `UGSS_InteractionManager`, then `GSS_InteractionManager_WBP_C` | native, BP widget | HUD prompts: `OnHandleActorUpdated(Actor)`, `HoldedInteractionStart` / `End`, `TrashBinMarkers` (`AObjectiveMarker*` array) |
| `UGSS_PlayerOverlay`, then `GSS_PlayerOverlay_WBP_C` | native, BP widget | `UpdateHandleActor(Actor)` |
| `GSS_ThrowMiniGame_WBP_C`, `ThrowMiniGameOverlay_C`, `ThrowMiniGame_Score_WBP_C` | BP widgets | Throw aim and score UI. Binds `GSSGameState.OnPlayerThrowed`, reads `GSSGameState.ThrowDistanceRecord`. `PlayerSpawnedActor` fires when a held actor is spawned for the player |
| `UInventoryComponent` | native | `Slots` / `NotFoundItems` (`TArray<FSlotStruct>`), `CurrentCapacity`, `MaxCapacity`, `bIsPlayerStateInventory`, `OnInventoryUpdated`; `AddSoftItem`, `RemoveSoftItem`, `ExportInventoryItems` |
| `APickUpItem_Base_C` | BP (`AActor`) | World pickup that grants `ItemClass` (`TSoftClassPtr<AItem>`), gated by `RequiredGameplayTag`; not traced |

`ACashShop:OnHandleItem` is the register minigame grabbing a belt product (`CashShop:SetHoldingItem`, then `CashShop_BP_C:OnHandleItem`; `shop.md` flow D). It has nothing to do with the player's handle actor.

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AGSSCharacterBase.HandleActor` (0x0520) | `AActor*` | What the player holds or uses (product, pistol, tool, pallet) | pickup, shelf take or place, throw, tool spawn or put away, pistol |
| `AGSSCharacterBase.OnHandleActorUpdated` (0x0510) | delegate `HandleActorUpdate(Actor)` | Broadcast on every handle change; the HUD widgets are bound to it | with `HandleActor` |
| `AGSSCharacterBase.HandleActorInventory` (0x04F8) | `UInventoryComponent*` | Named `HandleActorInventory`; runs `LoadGameBeginPlay` a few times a minute in the probe trace. Its use is unknown and nothing traced fills it (hypothesis: unused leftover) | unknown |
| `AGSSCharacterBase.ItemInventory` / `AirplaneItemInventory` / `CollectiblesItemsInventory` | inventories | Personal inventories | add/remove |
| `AGSSPlayerCharacter.HandlePoint` / `HeldGrinderPoint` | `UArrowComponent*` | Attach points for held items | static |
| `AGSSPlayerCharacter.PhysicsHandleComponent` | `UPhysicsHandleComponent*` | Physics-handle grab. No Blueprint touches it (hypothesis: native heavy-prop drag, or unused) | grab/release |
| `AGSSPlayerCharacter.TraceTypesWithHandleActor` / `DefaultTraceTypes` | object type arrays | Trace channels switch while holding (bins become targets) | handle change |
| `AItem.OwnerCharacter` (0x02D0) | `AGSSCharacterBase*` | Owner. Belt products get the customer here (`shop.md`); for a held item, the holder (hypothesis) | spawn, pickup |
| `AItem.PlayerHandlPoint` | `FTransform` | Offset of the item in the hand | static per class |
| `AItem.ItemStruct` | `FItemStruct` | Texture, Price, Name, ItemSize, Capacity, Description. **No ID field** | static |
| `AItem.IsPublic`, `bIsGhost`, `bIsLockedFromQuest` | bool | Public vs player-owned, placement ghost, quest lock | spawn / quest |
| `AProduct.bIsPickable`, `bAllowInteraction` | bool | Pickup gates (`GetAllowInteraction` is checked on pickup) | `SetAllowInteraction` |
| `AProduct.ThrowMultiplier` | float | Throw force scale | static |
| `ATrashItemBase.bBeingCleaned` | bool | Claimed by a cleaning employee (`Employee_Cleaning_C` calls `SetBeingCleaned`) | employee claim |
| `ATrashBin.CurrentCapacity`, `bIsFullTrashBin` | float, bool | Bin fill | trash in (`UpdateTrashBinCapacity`), `EmptyTrash` |
| `Container_BP_C.OverlapingTrash` | actor array | Bags lying inside the big container. They stay as actors (five earlier bags were inside `Container_BP_2` in the probe trace) | bag lands in or leaves the box |
| `UInventoryComponent.Slots[]` | `FSlotStruct` | `ItemClass` (soft class), `QuantityItem`, `Row` (data-table row), `Price`, ... | add/remove |
| `AGSSGameState.TotalTrashItems` / `HouseTrashItems` / `ToiletTrashItems` | `TArray<ATrashItemBase*>` | Live trash registry (`maintenance.md`) | trash spawn / dispose |
| `AGSSGameState.ThrowDistanceRecord`, `OnPlayerThrowed` | float, delegate `PlayerThrow(IsNewRecord, ThrowedActor)` | Throw stat, saved in `FGameStateSave.ThrowDistanceRecord`; only the throw widgets read it | bin throw (`UpdateThrowDistance`) |

**Who uses a station.** `AInteractableActor:GetCurrentUser` is not the player: it returns the head of the station's queue, `Waypoints[0]`, which is a customer (read from the exe's disassembly, `shop.md`). `GetCurrentEmployee` is probably `EmployeeeWayPoint` (hypothesis). The player using a station is stored per station type: `ACashShop.bMinigameActive` (register), `FuelStation_Bp_C.Pistolet.ChildActor.PistolUser` (pump nozzle, `fuel.md`), and on the served customer's task `UTaskBase.Assistant` (set by `TaskBase:StartAssistant`).

## Flow

These are from trace 1, 0-12 s. Trash: `TrashItem_PrologueTrash_C`, items `TrashItem37`, `31` and `17`. Bins: `TrashBinSmall_In_C` `Trashcan_BP2` and `Trashcan_BP_18`.

**A. Look at trash (0-1.3 s, every frame, muted above 15 calls/s)**
1. `GSSPlayerCharacter:GetIsHandleActorEqualBYClass` x3 (N): what am I holding?
2. `00_TrashItem:DisplayInteractionInfo` (S) calls `00_TrashItem:CanDisplayInteractionInfo` (S; compares the trash `ItemSize` with what is held) and `Item:DisplayInteractionInfo` (N).
3. `Item:CanBeInteractable` (N), `Product:GetInteractionName` (N), then `Interaction_Info_WBP:SetImageVisibility` and `WBP_KeyBindedAction:UpdateKeyInfo` (S). This is local UI. The per-frame trace itself never shows up (hypothesis: native tick calls `PlayerTraceLine` directly).

**B. Pickup (1.300 s, LMB)**
1. `PlayerCharacter_BP_C:InpActEvt_LPM_K2Node_InputActionEvent_10` / `_18` (S), then `Action_LPM_Pressed` (S) and `ForceTraceLine` (S).
2. `Product:GetAllowInteraction` (N): the pickup gate.
3. `00_TrashItem:SimpleInteraction` (S) calls `Item:SimpleInteraction` (N).
4. `GSS_PlayerOverlay:UpdateHandleActor` (N) and `GSS_InteractionManager:OnHandleActorUpdated` (N): the handle actor is now the trash.
5. `ObjectiveMarker_BP:ReceiveBeginPlay` x6 (S): trash-bin markers (`TrashBinMarkers`) appear; then `GSS_ThrowMiniGame_WBP:CustomEvent_0` and `Dirty_Widget_C:OnDirtyLevelUpdated_Event_0`.
6. `Item:DisableInteractionInfo` on the `Container_BP`s; the bins now poll `TrashBinSmall_In/BP:DisplayInteractionInfo` and `CanBeInteractable` every frame.
7. `Product:BeginOverlapOnTrash` (N) fires **while the item is still held** (1.300, 1.350, 1.533 s), so overlap alone is not disposal.
8. `Action_LPM_Released` (1.401 s).

The native `Item:SimpleInteraction` changes the handle without a visible `GSSCharacterBase:SetHandleActor` (see "Handle changes" below).

**C. LMB while holding (2.867 s):** `Action_LPM_Pressed`, then `00_TrashItem:UseItem` (S) and `Item:UseItem` (N). There's no handle change and no visible effect. The probe trace shows LMB always passes `Throw=False, AimingTime=0`, so with no target under the cursor it does nothing.

**D. Throw (3.384-3.450 s, RMB)**
1. `PlayerCharacter_BP_C:InpActEvt_RPM_K2Node_InputActionEvent_20`, then `Action_RPM_Pressed`; `ThrowMiniGameOverlay:Construct` / `SetText` every frame (aim charge, local UI).
2. `ThrowMiniGameOverlay:Andrzej`, `WBP_ThrowMinigame:Destruct`, `InpActEvt_RPM_K2Node_InputActionEvent_21`, then `Action_RPM_Released`.
3. `PlayerCharacter_BP:SD Try To Use Item On Human Base` (S): first tries to use the item on an NPC.
4. `00_TrashItem:UseItem` (S) calls `Item:UseItem` (N) with `Throw=True` and `AimingTime` = the RMB hold time (0.1834 s for a quick tap in the probe trace).
5. `UpdateHandleActor` and `OnHandleActorUpdated` (handle cleared), `ObjectiveMarker_BP:ReceiveDestroyed` x6, `GSS_ThrowMiniGame_WBP:CustomEvent_0`.

**E. Flight and landing (3.800-6.0 s)**
1. `Product:BeginOverlapOnTrash` (3.800 s, N).
2. `00_TrashItem:ReceiveHit` (S), repeated 3.867-4.25 s and then muted (bounces); each comes with `Dirty_Widget_C:OnDirtyLevelUpdated_Event_0`.
3. `Product:HandleLanding` x4 (6.000-6.017 s, N) on `TrashItem5_2`, which is **not** a thrown item (hypothesis: a resting item knocked by the second throw settles).

None of the three throws (3.450, 5.601, 8.184 s) went into a bin, so trace 1 has no bin calls.

**F. Station use: fuel pump (10.834 s; details in `fuel.md`)**
1. `ForceTraceLine`, then `FuelStation_Bp:SimpleInteraction` (S) and `Item:SimpleInteraction` (N).
2. `InteractableActor:GetCurrentUser` x2 (N): is a customer at the pump?
3. `FuelPistol:PistolUse` (S) calls **`GSSCharacterBase:SetHandleActor`** (N), then `UpdateHandleActor` / `OnHandleActorUpdated`, `FuelStation_Bp:OnPistolUserchanged`, `PistolUserChanged` and `TaskBase:StartAssistant`.
4. `GetCurrentUser` is then polled every frame (muted).
5. Put back (11.501 s): `PistolUse`, `PutDownPistol`, `SetHandleActor`, `PistolUserChanged`, `TaskBase:StopAssistant`.

**G. Trash into a container (trace `2026-12-01_trash-throw-into-container.log`)**

The player holds `TrashItem37` (`TrashItem_PrologueTrash_C`) next to the big `Container_BP_2` (a `Container_BP_C`), aims with RMB (1.817 s) and releases (2.950 s).
1. (2.700-2.767, **while still held**) `TrashBin_Base_BP_C:BndEvt__Box_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature` and `Container_BP:OnComponentBeginOverlap` (S), and `Product:BeginOverlapOnTrash` (N) on the item. Then `00_TrashItem:ReceiveHit` bounces (2.817-2.867). The held item already touches the bin before release.
2. (2.950) `Action_RPM_Released`, `SD Try To Use Item On Human Base`, then `00_TrashItem:UseItem` (S) and `Item:UseItem` (N), which runs:
   - `GSS_PlayerOverlay:UpdateHandleActor` and `GSS_InteractionManager:OnHandleActorUpdated` (the handle clears),
   - `ObjectiveMarker_BP:ReceiveDestroyed` x6 (the bin markers go away),
   - **`TrashBin_Base_BP:OnOnverlapedActor` (S), `TrashBin:UpdateTrashBinCapacity` (N), `Container_BP:OnTrashBinCapacityUpdated` (S)**, then `TrashBin:UpdateThrowDistance` (N) and `ThrowMiniGame_Score_WBP:Construct` / `AchievementCheck` (the throw score popup).
   So the bin is credited **synchronously inside `UseItem`**, from an overlap that already exists at release, not from a later landing.
3. (3.217) `Container_BP:OnComponentEndOverlap`; (4.284) `Product:DeactivatePhysicsOnTimer`: the item comes to rest.
4. No destroy call follows. At 5.167 the same `TrashItem37` is picked up again.

**H. Trash bag: empty a small bin, throw the bag into the container (trace `2026-12-01_trash-bag-empty-bin-throw-container.log`, level 2 save)**
1. (3.267) Tool radial menu: `PlayerCharacter_BP:SpawnTool` calls **`GSSPlayerCharacter:SpawnPlayerItem`** (N), then `BigTrashBag_BP_C:ReceiveBeginPlay` / `BigTrashBag:RefreshMesh`, `OnHandleActorUpdated` and `KeyItem:BeginPlayDelayed`. Tools are **actors spawned on demand** and held as the handle actor.
2. (3.701) LMB with the bag on `Trashcan_BP2` (a `TrashBinSmall_BP_C`): `BigTrashBag_BP_C:InpActEvt_LPM_K2Node_InputActionEvent_0`, `TrashBinSmall_BP_C:SimpleInteraction`, then **`TrashBin:EmptyTrash`** (N), which runs:
   - `TrashBinSmall_BP_C:OnTrashBinCapacityUpdated` (the small bin is now empty),
   - **a new `Trash_FinalProduct_C`** (the full bag), `Product:ActivatePhysicsOnObjectForFewSeconds` and `Dirty_Widget_C:OnDirtyLevelUpdated_Event_0`.
   The same press also runs `Item:UseItem` on the bag tool.
3. (4.434) The empty bag tool is put away: `HandleOpeningOfToolMenu`, `BigTrashBag_BP_C:ReceiveDestroyed` / `ClearPointers`, **`GSSCharacterBase:SetHandleActor`** (N, `NewHandleActor=None` in the probe trace), `OnHandleActorUpdated`.
4. (6.096) Pick up the full bag: `Product:GetAllowInteraction`, `00_TrashItem_C:SimpleInteraction`, `Item:SimpleInteraction`, `OnHandleActorUpdated`.
5. (8.663) RMB release next to `Container_BP_2`: `00_TrashItem_C:UseItem`, `Item:UseItem`, `OnHandleActorUpdated`, `TrashBin_Base_BP:OnOnverlapedActor`, **`TrashBin:UpdateTrashBinCapacity`**, `Container_BP:OnTrashBinCapacityUpdated`, `UpdateThrowDistance` (score popup). The bag's `Box` begin-overlap in the same frame **runs `UpdateTrashBinCapacity` a second time, and both calls count** (`TrashCapacity=100` twice; 4218 to 4418).
6. (8.713-9.196) `Product:DeactivatePhysicsOnTimer`, bounces (`ReceiveHit`), then `Container_BP:OnComponentEndOverlap`. The recording ends with the bag still there.

**I. Shelf by hand, warehouse, bag (probe trace `2026-12-01_probe-reads-shelf-trash-time.log`, with parameters)**
1. (9.401) Empty-handed LMB on `BigStandSoftDrinks_lvl1_C`: `00_Stand_C:SimpleInteraction`, `Item:SimpleInteraction` (N), then `OnHandleActorUpdated(Actor=SoftDrink_6_C_2147479312)` and `GSS_ThrowMiniGame_WBP_C:PlayerSpawnedActor`. Taking one product off a shelf **spawns a product actor** with a runtime name and puts it in the hand.
2. (11.718) LMB holding it, aimed at the same shelf: `Item:UseItem(Throw=False, AimingTime=0)` on the product, then `00_Stand_C:SimpleInteraction` and `Item:SimpleInteraction` on the shelf, then `OnHandleActorUpdated(Actor=None)`. The product goes back on the shelf (`shop.md` flow B) and the actor is gone.
3. (18.001) Warehouse by hand: `Empty_InventoryItem_WBP_C:SpawnDroppedItem`, `Product:PickUpProduct` (N), `OnHandleActorUpdated(Actor=SoftDrink_6_C_2147479142)`, `GSSFunctionLibrary:RemoveFromSpecifiedPlayerInventory`.
4. (26.619-27.789) Bag tool, empty `Trashcan_BP_18` (`TrashBin:EmptyTrash`, new `Trash_FinalProduct_C_2147478897`), put the tool away (`SetHandleActor(NewHandleActor=None)`).
5. (28.623) Pick up the bag. (31.990) `Product:DeactivatePhysicsOnTimer` on it, 5.0 s after it spawned with `ActivatePhysicsOnObjectForFewSeconds` (hypothesis: a fixed 5 s physics window).
6. (32.140) Quick RMB tap: `00_TrashItem_C:UseItem(Throw=True, AimingTime=0.1834)`, then the double `UpdateTrashBinCapacity(TrashCapacity=100, IgnoreLimit=False)` on `Container_BP_2` as in H.5.
7. (31.8-32.3) Five other `Trash_FinalProduct_C` actors (`..._2147480432` to `..._2147480446`) overlap the container's `Box`: bags thrown in earlier play are still lying inside it as actors.

**J. Drop, long throws, litter into a small bin (trace `2026-12-02_item-drop-throw-litter.log`, with parameters)**
1. (1.684) Take a `SoftDrink_6_C` off `BigStandSoftDrinks_lvl1_C`, as in I.1.
2. (5.546) RMB tap: `Action_RPM_Released`, `SD Try To Use Item On Human Base`, then `Item:UseItem(Throw=True, AimingTime=0.083)` and `OnHandleActorUpdated(Actor=None)`. A drop is a throw with a tiny aim time. The product then lay for 4.9 s with no physics or rest call.
3. (10.464) Pick it up: `Product:GetAllowInteraction`, `Item:SimpleInteraction`, `OnHandleActorUpdated(Actor=SoftDrink_6_C_...)`. No `Product:PickUpProduct`, which is only the warehouse path (I.3).
4. (13.989) Long throw, `UseItem(Throw=True, AimingTime=2.0)`. `Product:DeactivatePhysicsOnTimer` fires on the same product at 15.838, 20.477 and 25.851, so it is a repeating timer, not a one-off rest call. `HandleLanding`, `GetProductLanded` and `SetThrowStatus` never fire. The product is still in the world when the trace ends at 41.9 s, 28 s after the throw.
5. (24.415-25.185) Bag tool (`SpawnPlayerItem`), LMB on `Trashcan_BP_18`: `TrashBin:EmptyTrash`, `TrashBinSmall_BP_C:OnTrashBinCapacityUpdated`, a new `Trash_FinalProduct_C` with `Product:ActivatePhysicsOnObjectForFewSeconds`, and `TrashBin_Base_BP_C:OnOnverlapedActor` as the new bag touches its own bin (no `UpdateTrashBinCapacity` follows). Then `Item:UseItem(Throw=False, AimingTime=0)` on the tool, and `SetHandleActor(NewHandleActor=None)` when it is put away. Same as H.2-3.
6. (25.818-29.768) Pick up the bag and throw it long (28.318, `AimingTime=1.93`). `00_TrashItem_C:ReceiveHit` at 28.618, 0.3 s after release, then more hits while it rolls (muted). At 29.535 `00_TrashItem_C:OnAiCharacterOverlap`: it hit a customer, whose `AIHumanBase_BP_C:ReceiveAnyDamage` runs. `DeactivatePhysicsOnTimer` on the bag at 29.768 (5.0 s after it spawned), 38.631 and 39.781. No destroy; the bag stays.
7. (37.298-38.998) Pick up a `Trash_Paper_2_C` and tap RMB beside `Trashcan_BP2` (`AimingTime=0.1`). Inside `Item:UseItem`, in the release frame: `OnHandleActorUpdated(Actor=None)`, `TrashBin_Base_BP_C:OnOnverlapedActor`, `TrashBin:UpdateTrashBinCapacity(TrashCapacity=25, IgnoreLimit=False)`, `TrashBinSmall_BP_C:OnTrashBinCapacityUpdated`, `TrashBin:UpdateThrowDistance` and the `ThrowMiniGame_Score_WBP_C` popup. The bin's `Box` begin-overlap then runs `UpdateTrashBinCapacity(25)` a second time, as with the bag in H.5. Small litter is credited at release like the bag.
8. No `ReceiveDestroyed`, `FlyToBag` or `TimedDestroyTrash` for the paper in the 3 s left in the trace. `00_TrashItem_C` implements `ReceiveDestroyed`, so a destroy would have shown; any removal comes later or through native `K2_DestroyActor` paths the tracer can't see.

Neither products nor trash have a single "came to rest" call. A transform stream has to watch the actor's velocity or whether its root still simulates physics.

### Handle changes

Every observed handle change fired `GSS_InteractionManager:OnHandleActorUpdated(Actor)` and `GSS_PlayerOverlay:UpdateHandleActor`: trash pickup and throw, shelf take and place, warehouse take (`PickUpProduct`), tool spawn (`SpawnPlayerItem`) and put away, pistol take and return. `GSSCharacterBase:SetHandleActor` shows up only when a Blueprint calls it. In bytecode those are `FuelPistol_C`, `PlayerCharacter_BP_C` (tool menu), `SupBox_BP_C` (pallet), `CarDoor_Base_BP_C`, `Computer_C`, `ComputerRacing_C` and `Digger_BP_C`. Native paths (`Item:SimpleInteraction`, `Item:UseItem`, `Product:PickUpProduct`) change it in C++ (hypothesis: they call the C++ setter directly, which skips ProcessEvent).

### From the bytecode

- **Physics is native only.** No Blueprint calls `Item:SetItemPhysic`, `Product:PickUpProduct`, `HandleLanding`, `SetThrowStatus`, `DeactivatePhysicsOnTimer`, `DestroySelfYolo` or `TrashItemBase:TimedDestroyTrash`, and none touches `PhysicsHandleComponent`. `ActivatePhysicsOnObjectForFewSeconds` is called only by `TrashBinSmall_BP_C` (the bag it spawns). A co-op transform stream must read the actor's transform rather than hook physics calls.
- **No drop input.** `PlayerCharacter_BP_C`'s input events have LMB, RMB, F, rotate, number keys and the tool menu, but no drop. LMB passes `Throw=False` (use on the target); RMB release passes `Throw=True` with the hold time, so a short tap is the game's drop. `ReleaseHeldItem` is called only by `LiftBox_C` (the pallet). `ClearHandleActor` is called by `PlayerCharacter_BP_C` (tool spawn) and `DE_Base_C`. Flow J confirms a tap is `AimingTime=0.083`.
- **Bins.** `TrashBin_Base_BP_C`'s ubergraph reads `GSSCharacterBase.HandleActor`, `GSSPlayerCharacter.CharacterMinigameState` and the item's `ItemSize` against `TrashBin.SingleTrashMax`, calls `UpdateTrashBinCapacity` and `UpdateThrowDistance`, and has a `K2_DestroyActor` (hypothesis: an item small enough is destroyed on entry; the paper in flow J was not destroyed within 3 s). `Container_BP_C` lists the overlapping bags (`OverlapingTrash`) and also calls `K2_DestroyActor` (hypothesis: on emptying). The garbage truck's `GoToGarbage_C` and `Employee_Cleaning_C` call `TrashBin:EmptyTrash`.
- **Trash hitting people.** `00_TrashItem_C`'s ubergraph calls `GameplayStatics:ApplyDamage`, `AICharacterBase:UpdateCharacterDirtyStatus`, `GoToHome` and `K2_DestroyActor`, and edits `GSSGameState.HouseTrashItems` / `ToiletTrashItems` (`maintenance.md`).
- **Dirt meter.** `Dirty_Widget_C` binds `GSSGameState.OnDirtyLevelUpdated` and only redraws. The dirt level itself belongs to `maintenance.md`.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `GSS_InteractionManager:OnHandleActorUpdated` (or `GSS_PlayerOverlay:UpdateHandleActor`) | post | Not used: `game/items` polls `HandleActor` instead. **Main held-item signal.** Fires on every handle change, with the new actor as `Actor` (`None` when the hands empty). It exists only for the local player (HUD widget). Read `AGSSCharacterBase.HandleActor` to confirm, then report the hold |
| `AGSSCharacterBase.HandleActor` (0x0520) | poll | **Used** (`HeldItems`): read on the local pawn every frame. Catches every path, native or Blueprint |
| `Item:SimpleInteraction` | pre | **Used** (`HeldItems`): when `self` is a product, remember where it lay, so the pickup can name the copy every machine loaded from the save. Blocking it was not needed |
| `Product:GetAllowInteraction` | post | **Used** (`ItemShare`): returns `false` while another player holds the item (hypothesis: the pickup checks it, flow B.2) |
| `Item:CanBeInteractable` | post | **Used** (`ItemShare`): returns `false` while another player holds the item, so no prompt shows |
| `Item:UseItem` | pre + post | `Throw` and `AimingTime` are readable params. Post: if the handle cleared, read the item's transform and velocity and start the release stream |
| `00_Stand_C:SimpleInteraction` | post | Shelf take (spawns a held product) or place (destroys it). Stock already syncs through `ShelfShare`; the spawned actor needs spawn sync |
| `GSSPlayerCharacter:SpawnPlayerItem` | post | Not used: a tool spawned into the hand shows up in `HandleActor`, which `ToolCarry` polls |
| `GSSCharacterBase:SetHandleActor` | pre | BP-driven handle changes (pistol, tool put away, pallet) with `NewHandleActor`. Not enough alone |
| `Product:BeginOverlapOnTrash` | n/a | Fires while held too, so it is not a disposal signal |
| `Product:DeactivatePhysicsOnTimer` / `Product:HandleLanding` | n/a | Not rest signals. `DeactivatePhysicsOnTimer` repeats every few seconds on a lying item and `HandleLanding` never fired for a thrown one (flow J). Detect rest from the actor's velocity or its root's physics state |
| `00_TrashItem_C:OnAiCharacterOverlap` | post | Thrown trash hit an NPC (flow J.6); the NPC takes damage. Host only |
| `TrashBin_Base_BP_C:OnOnverlapedActor`, then `TrashBin:UpdateTrashBinCapacity` | post | Bin credited, inside `Item:UseItem`, and possibly twice. Sync the resulting `ATrashBin.CurrentCapacity` from the host, never the calls |
| `TrashBinSmall_BP_C:SimpleInteraction` (calls `TrashBin:EmptyTrash`) | pre | Emptying a bin spawns a bag. Client: forward to the host |
| `00_TrashItem_C:ReceiveDestroyed` | post | Trash removed (`maintenance.md`) |
| `InteractableActor:GetCurrentUser` | n/a | The customer at the head of the queue, polled every frame. Not a player lock |
| `PlayerCharacter_BP:Action_RPM_Pressed` / `ThrowMiniGameOverlay:*` | n/a | Local UI only; never synced |
| `AGSSPlayerCharacter.bLMBPressed` (0x0949), `DisplayedActor` (0x0A00) | poll | **Used** (`GestureShare`): a press and what the prompt shows give the click gestures |

## Authority plan

The generic pieces in `ADDING.md` cover most of this: spawn sync for actors created at runtime, the field mirror for plain values the host owns, and call forwarding for a client action the host must run.

| Decision / change | Who decides | Clients do |
|---|---|---|
| Item identity | host | Level-placed items go through `EntityRegistry` by path (names match across machines). Runtime-spawned held items (shelf take, warehouse take, tools, bags from `EmptyTrash`) go through spawn sync: the host assigns the net id |
| Who holds item X | host, first claim wins (`core::ItemTable`) | **Shipped for products** (protocol 27): pick up locally and report it. If the host says another player has it, let go (`SetHandleActor(None)` and a detach) and follow that player's stream |
| What each player holds | holder streams the item's pose, host relays | **Shipped for products and trash**: the real item floats where the holder's hand is, interpolated, with physics and collision off. Nothing is attached to the puppet. **Tools**: mesh-only copies attached to the puppet (`ToolCarry`) |
| Released item motion | the releasing player simulates (it saw the throw) and streams the transform; host relays | **Shipped for products**: the item is kinematic and interpolated, like `AiTransforms` |
| Final rest transform | releasing player reports when the item's pose stays put, host commits | **Shipped for products**: everyone snaps to it, collision on and physics off. The game turns physics on again for the next throw (hypothesis) |
| Bin credited, `CurrentCapacity`, full state | host | **Done** (`maintenance.md`, "Implemented: trash bins"): the thrower's `UpdateTrashBinCapacity` calls go to the host as `BinFill`, and the host's level comes back as `BinState` |
| Empty a small bin into a bag | host | **Done:** `TrashBinSmall_BP_C:SimpleInteraction` waits for the host's yes (action 100), then runs on the client, whose bag is shared by the litter sync |
| Thrown trash hitting an NPC | host (hypothesis: the host checks the streamed item against its own NPCs) | Ignore local `OnAiCharacterOverlap` on puppets |
| Bags inside the container, trash removal | host | Apply spawn sync's destroy; never destroy trash locally (`maintenance.md`) |
| Station user (register, pump) | host lock table | **Shipped** (`game/shop/StationLocks`, protocol 6): `CashShop_BP_C:SimpleInteraction` and `FuelStation_Bp_C:SimpleInteraction` are skipped while another player holds the station |
| Prompts, outlines, trace line, throw aim, score popup, bin markers | local | Run normally |

## Sync design (draft)

### Implemented: station locks (protocol 6, `game/shop/StationLocks`)

`LockClaim` (60), `LockRelease` (61) and `LockState` (62) in `docs/protocol.md`. Each side watches its registers (`ACashShop.bMinigameActive`) and pumps (the nozzle's `PistolUser`). The host keeps the lock table and frees a leaving player's locks. `[Sharing] OnePlayerPerStation`.

### Implemented: held items (protocol 27, `game/items`)

`ItemSpawn` (110) to `ItemGone` (115) in `docs/protocol.md`, "Items". `[Sharing] ShareItems`. Covers shop products (`AGasStationProduct`): taken off a shelf or out of stock, carried, dropped, thrown, picked up again and put on a shelf. Trash (`ATrashItemBase`, full bags included) in hands goes through it too; where trash lies, appears and is cleaned up is `maintenance.md`'s litter sync. Tools (`AKeyItem`) go through `ToolCarry` below; the pallet and the register's belt products are left alone.

- **`HeldItems`** reads the local pawn's `HandleActor` every frame. A product appearing there is a pickup, and it leaving is a release (the actor still exists: it was dropped or thrown) or the end of the item (the actor is gone or hidden: put on a shelf). A released item is watched until its pose stays put (`core/sync/ItemMotion`); there is no landing call (flow J).
- **`ItemShare`** reports those changes (the host to its own `core::ItemTable`, a client to the host), streams the pose of every item this machine moves at 20 Hz, and applies other players' items. The host names new items; a client asks with `ItemAnnounce`.
- **`ItemReplicas`** is each machine's actor per item id: its own, the copy it loaded from the save (matched by class within 25 cm of where it lay), or one it spawned from the class like the warehouse does (flow I.3). Items another player moves have physics and collision off and follow the interpolated stream; resting items sit at the owner's final pose with collision on and physics off.
- **Gates:** `Product:GetAllowInteraction` and `Item:CanBeInteractable` return `false` for an item another player holds. If a pickup still gets through (both players clicked within one round trip), the host refuses the later claim and that player's game lets go (`ItemActors::drop_from_hand`: `SetHandleActor(None)`, then `K2_DetachFromActor`).
- **Leaving:** the host takes over a leaving player's items and lets them fall by physics, then reports where they land.
- **Gone:** the owner's `HeldItems` checks every owned item each frame, so one destroyed or hidden while held or flying (a bin's overlap inside `UseItem`, a shelf) goes out as `ItemGone`. A copy that dies later with no hand entry left is reported by the 1 s copy check: on the host when nobody or the host owns it, on a client when the client owns it (sent to the host). In the 2026-12-11 23:30 test the host's items were not destroyed in the container: they went out as `ItemGone` at 23:44:10.24, when the garbage truck emptied bin 116.
- **Silent owner:** an owner sends a pose at least once a second while it holds or moves an item (`PoseGate` keepalive). A copy following a player who has sent nothing for it for 5 s (`core::StreamWatch`) gets physics and collision back and falls where it is (`item N has had no pose from player P for 5 s; it falls here`); the next pose sets it up to follow again, and a rest or gone message places or removes it as usual.
- **Rest pose:** a copy put down at its owner's rest pose is made Movable after `SetItemPhysic(false)` too. Without that the move to the rest pose was ignored (a Static root), so the copy stayed where the last interpolated pose had left it.
- **Mobility:** `SetItemPhysic(false)` also makes the product's `MainMesh` Static, and a Static root ignores `K2_SetActorLocationAndRotation`. Copies that follow another player are set back to Movable (`SetMobility`) after it; without that they stay where they lay (first test, 2026-12-03).
- **Checking copies alone:** with `GSSCOOP_ITEM_TEST=<product class path>` set (for example `/Game/Blueprints/Items/Food/Food_1.Food_1_C`), each instance spawns one copy 1.5 m in front of its player 5 s into the session and logs its mesh, mobility and position. Clicking it in the host's window takes the normal pickup path, so `launch-two.ps1 -Auto` plus a click shows whether the client's copy follows.

Hypotheses this rests on, for the first two-player test:
- A product spawned from its class (no shelf involved) can be picked up, dropped and thrown like a shelf-spawned one. Confirmed for picking up and dropping: a `Food_1_C` spawned this way showed its mesh and the host picked it up and dropped it (2026-12-03).
- `SetItemPhysic(false)` plus `SetActorEnableCollision(false)` stops a copy from falling or pushing players, and the game turns physics back on itself when someone throws it. The copy follows the host's hand and lands where the host's did (2026-12-03, host to client); client to host is untested.
- Putting a product on a shelf destroys (or at least hides) the actor in the same frame the handle clears, so it reads as gone rather than dropped.
- Save-loaded products lie at the same spot on both machines, so the 25 cm match finds the right copy. If not, a pickup leaves a duplicate behind on the other machine.
- `SetHandleActor(None)` and a detach are enough to take a product out of a player's hands without breaking the hand or the HUD.

### Implemented: tools in hand (`game/items/ToolCarry`)

`ToolCarry` (message 200) in the reserved range; `docs/protocol.md` still needs its row. `[Sharing] ShareItems`. It works like the pallet's `PalletCarry`:
- Each machine reads its own pawn's `HandleActor` every frame. If it is an `AKeyItem`, `ToolMeshes` lists the tool's visible mesh components that have a mesh (at most 4, found again every second because items load meshes in the background). Each part is sent relative to the tool actor's root (`core::part_in_tool`), and the root's turn relative to the holder's view (`GetControlRotation`) goes in `grip`. Looking up or down no longer changes anything; only the tool's own animation or a turn in view does.
- A skeletal part also sends its animation: the component's `AnimClass` in Blueprint mode, or the animation it plays in single-node mode (`AnimSingleNodeInstance:GetAnimationAsset`, else `AnimationData`). The bag tool's mesh is `TrashBag_SK` with `/Game/Assets/Characters/Props/TrashBag_SK/TrashBagAnimBp.TrashBagAnimBp_C` (flow H trace).
- `core::ToolReporter` sends it when the tool, its meshes or their animations change, and again when a part moves 5 cm or a part or the grip turns 8 degrees, at most 10 times a second. An empty `tool_class` means the tool was put away. The host relays it with `sender` set, and `core::ToolBoard` gives a joining player the current holders.
- **Moves carry the pose only.** A move of the same tool with the same meshes, animations and use goes out as `ToolPose` (message 25): `sender`, `shape`, `grip`, each part's offset and turn packed like `ItemPose` (15 bytes a part), and `seq`, without the class and mesh paths. `shape` is `core::tool_shape` of the full `ToolCarry`, a hash of the class and each part's mesh, skeletal flag and animation; a receiver (and the host's `ToolBoard`) applies the pose only to the tool with that shape (`core::apply_pose`) and drops it otherwise. The tool, a mesh, an animation or the use changing, and the resting pose after the moves stop, still go out as a full `ToolCarry`, so a joiner and a dropped packet never leave a copy without its paths.
- **Channels.** A change of tool, meshes, animation or use is reliable. A move is unreliable, and once the moves stop for half a second the tool is sent once more reliable, so where it rests always arrives (`core::StreamSettle`). The host does the same for what it relays: a move goes on unreliable, and the last one again reliable to the others once that player's moves stop. The two channels are not ordered against each other, so every message carries the holder's `seq` and a receiver drops one that is not newer than the last it took from that player (`core::SeqGate`); a move that lands after its player left is dropped too. A `ToolCarry` is checked only against the last `ToolCarry`, so a reliable one that a newer unreliable `ToolPose` overtook still brings the new tool.
- The others spawn a `StaticMeshActor` or `SkeletalMeshActor` per part with the same mesh and no collision, and attach it to the holder's puppet. A skeletal copy gets the animation: `SetAnimClass` for an anim Blueprint, `PlayAnimation` (looping) for a single animation. The tool class, meshes and animations load in the background first (`asset_ready_waiting`), and are never finished with a blocking load: a slow one is asked for again and the copy shows late. A put-away copy is hidden, stops ticking and is kept in `ToolPartPool` (up to 24, by mesh), so taking the same tool out again shows it again instead of spawning; a kept copy that already plays the wanted animation is taken first. When only a part's animation changes, the copy keeps its actors and only that part gets the new one. An anim Blueprint that reads its owner finds a `SkeletalMeshActor` there, its casts fail and it keeps its default values. If no anim instance comes up, the copy stays in its reference pose and one warning is logged. Nothing of the tool's own class runs there, so there are no widgets, markers or input on the wrong screen, and nobody can pick it up.
- **In the hand.** `PuppetHands` (`game/items/ToolHand`) finds the right hand on the puppet's `Mesh` once per puppet: first a socket for held things (`RightHandSocket`, `hand_rSocket`, `Hand_R_Socket`, `RHandSocket`, `hand_r_socket`, `Hand_RSocket`), then the bones through `GetNumBones` / `GetBoneName` and `core::pick_hand_bone` (known names such as `hand_r`, `RightHand`, `Bip01 R Hand`, then any name with "hand" and a right-side marker that isn't a finger, twist or IK bone). The bone names of the NPC skeletons aren't in the dumps, so which one wins is logged. Without one (or for the fallback cube) the hand is taken as 15 cm ahead and 25 cm right of the puppet's centre.
- Every frame `core::tool_root` puts the tool's root at the hand from the hand's position and the puppet's yaw only. The hand bone's own axes are unknown, so its rotation isn't used. The parts follow the root at their sent offsets.
- The copy's box (`GetActorBounds` with every part placed from a root at the origin) is taken once at spawn for the upright holds.
- **Use.** The holder sends `in_use` (its `AGSSPlayerCharacter.bLMBPressed`, the use button for every tool) and `uses`, a press counter, so a click shorter than one send still shows. Either change is sent at once. The viewer's `core::ToolUseClock` eases a motion in over 0.15 s, keeps it at least 0.6 s per press and eases it out over 0.25 s. While it runs, `core::swing_about` turns and moves the copy about the hand by `core::use_motion` (see the table), and `ToolBodyAnim` loops the hold's body animation on the puppet's `Mesh` anim instance (`PlaySlotAnimationAsDynamicMontage`, 1000 loops, `Montage_Stop` when the use ends). A hold lists one animation per body skeleton, because UE 4.27 plays an animation only on the exact skeleton it was made for (`USkeleton::IsCompatible` is pointer equality) and puppets come with either skeleton. `core::BodyAnimPick` loads them in the background in order and takes the first whose `AnimationAsset.Skeleton` is the anim instance's `CurrentSkeleton` (the mesh's `SkeletalMesh.Skeleton` before that is set); a puppet given another look picks again. The slot is read from that animation's own montage (`SlotAnimTracks[0].SlotName`), else `DefaultSlot`, and the montage loads before the loop starts. Success logs `player N's puppet plays '<anim>' in slot '<slot>' (skeleton '<skeleton>')`. If none is made for the body one warning names each animation's skeleton (`... has no use animation made for it: Gss_Employee_Broom_Loop_03 is for 'NPC_Base_Skeleton'; ...; only the tool moves`), and if the body still refuses the chosen one the warning names the animation, slot and skeleton; either way only the tool moves.

**What first person does on use** (dumps of build 22000268). The broom's own Blueprint (`Broom_BP_C`) and its anim Blueprint (`/Game/Assets/Characters/Props/Broom_SK/NewBroom_AnimBp.NewBroom_AnimBp_C`, from the test logs) were not loaded when the bytecode was dumped, so how they sweep is not known. Native `ABroom` adds only a `BroomWidget`. `PaintRollerAnimBp_C` switches state on a float `Input` and casts nothing, so something outside it sets that value. `AHammer.UseHammerAnimation` is a montage, probably played on the hammer's own `MeshComp`. The player's body (`Player_AnimBp_C`) has no tool states. Employees sweep with a montage chosen for their body: `Employee_Cleaning_C` calls `GSSFunctionLibrary:GetMontageToPlayBasedOnSkeleton` on its `Montages Skeletons` (`FBaseCharacterSkeletonMontage`: `USkeleton* Mesh`, `Gender`, `MontageToPlay`, `TagMontage`). There are three sets of employee animations, one per body skeleton: the older modular NPC body (`NPC_Base_Skeleton`, `Animations/NPCs/...`: `NPC_Employee_Broom_Montage`, loop `Gss_Employee_Broom_Loop_03`), the newer male body (`ma_baseMesh_final_SK_Skeleton`, `NewBaseMesh/Animations/Employees/Cleaning/Ma_EmployeeSwippingFloor`, loop `Ma_EmployeeSwipingFloor_Loop`) and the newer female body (`NewBaseMesh/Female/Animations/Employees/Fe_EmployeeSwipingFloor_Montage`, loop `Fe_EmployeeSwipingFloor_Loop`). The sweep montages' `SpawnBroom` / `PlayAnimOnBroom` / `DespawnBroom` notifies spawn and animate an `EmployeeBroom_C` (`NPC_Ai_MasterAnimBp_C`, `NPC_NBM_Male_AnimBp_C`, `NPC_NBM_Female_AnimBp_C`), so a puppet plays only the loop sequence, not the montage, whose equip part would spawn a second broom. Puppets use these bodies too (`Customer_ma_Hoodie01_v01_C` is the older one, `AIHuman_NBM_Male_BP_C` the newer), the likely reason the first two-player test (2026-12-04) logged that a puppet couldn't play `Gss_Employee_Broom_Loop_03`: it was the only loop tried, and a newer body's skeleton refuses it (hypothesis from the dumps; the log lines now name the skeletons).

**Hold table** (`core::hold_for`, `core/sync/ToolHold.cpp`). The first entry whose name is part of the tool's class name or one of its parents' (Blueprint or native) wins. Offsets are from the hand in the puppet's facing (x forward, y right, z up, cm). The values are guesses from what the tools are, not measured on their meshes.

| Name | Hold | Offset | Turn | Grip height | Use motion |
|---|---|---|---|---|---|
| `BigTrashBag` (bag tool) | upright | 0, 0, -6 | none | 1 (hangs from the top of its box) | none |
| `MoneyBag` (dirty money bag) | upright | 0, 0, -6 | none | 1 | none |
| `JerryCan` | upright | 0, 0, -6 | none | 1 (by the handle on top) | none |
| `Broom` | upright, far end down | 10, 0, 0 | pitch 15 (bottom forward) | 0.75 | sweep: roll 22 and yaw 8 degrees, 6 cm sideways, 1.1 Hz; body loop for its skeleton: `Gss_Employee_Broom_Loop_03`, `Ma_EmployeeSwipingFloor_Loop` or `Fe_EmployeeSwipingFloor_Loop` |
| `Shovel` | upright, far end down | 10, 0, 0 | pitch 15 | 0.75 | dig: pitch 20, 10 cm forward, 0.8 Hz |
| `Plunger` | upright, far end down | 8, 0, 0 | pitch 10 | 0.8 | pump: 12 cm down, 1.5 Hz |
| `PaintBrush` (paint roller) | as seen | 0, 0, 0 | `grip` | n/a | roll: 25 cm up and down, pitch 8, 0.9 Hz |
| `Tool_Rag` | as seen | 0, 0, 0 | `grip` | n/a | wipe: 15 cm sideways, yaw 10, 1.3 Hz |
| `Hammer` | as seen | 0, 0, 0 | `grip` | n/a | hammer: nods 35 degrees down, 2.2 Hz |
| `VacuumGun`, `DecalSprayingTool` | as seen | 0, 0, 0 | `grip` | n/a | shake: 2 cm and 2.5 degrees, 7 Hz |
| anything else (lock pick, handheld PC...) | as seen | 0, 0, 0 | the holder's `grip` | n/a | none |

- **Upright:** the tool stands on its longest side when that is clearly (1.5 times) longer than its height, so a broom modelled lying down stands up; the point `grip height` of the way up that side, from the end that goes down, in the middle of the box, sits at the hand. With no box it is placed like "as seen" without the grip turn.
- **Far end down** (`core::down_end`): in first person a long tool's working end is ahead of the eye and below it, and the handle is near the camera. The viewer turns the view's "ahead and down" direction (45 degrees below forward) into the tool's frame with `grip` and puts down the end of the long axis that points along it. If that direction is less than 0.2 along the axis the low end (box minimum) goes down, as before. It is decided once per copy and logged (`player N's Broom_BP_C stands on its +x end (...)`). Other upright holds keep the low end down.
- **As seen:** the root is at the hand, turned the way the holder sees the tool in first person (relative to the view) but about the puppet's yaw, so it doesn't tilt when the holder looks up or down.
- **Use motions** are made up to read well from a few metres, not copied from the game. They are in the puppet's facing and turn about the hand, so a broom held near its top swings its brush side to side.

Hypotheses for the first test:
- The tool's root is where the first-person hand holds it (`SpawnTool` attaches it with `K2_AttachToComponent`). The holder logs what the root is attached to and at which socket, so the first test shows it.
- A broom stood on its long side came out brush up in the first test. The far-end rule assumes the tool root's turn relative to the view is the first-person one; if `HandlePoint` doesn't follow the camera, a holder looking far up or down when taking the broom out could still flip it. Material changes made at run time (a paint brush's colour) don't show.
- `bLMBPressed` is assumed to be set by the native input for every tool. A tool whose use is not the left button (or a minigame that takes it) won't show.
- The NPC body may lack the employee montage's slot or use another skeleton; the log says which.

### Implemented: interaction animations (`game/players/GestureShare`)

**What the local player shows.** Nothing on the body for any of these. The player is first person: `Player_AnimBp_C` (on `Player_Modular_Base_01_Skeleton`) only blends locomotion, jumps and the head bob (bytecode), the only first-person montages in the dump are the prologue wake-up and the biker attack, and `PlayerCharacter_BP_C` plays a montage only through `PlayMontageCallbackProxy` for those cinematics. A product or tool just appears at `HandlePoint`. Puppets are NPC bodies, so they borrow the third-person animations the game's customers and employees use for the same actions, one per body skeleton, picked like the broom loop (`core::BodyAnimPick`, the first whose `Skeleton` is the anim instance's `CurrentSkeleton`).

| Gesture | Seen as | Older NPC body / newer male / newer female (sequence; slot from its montage) |
|---|---|---|
| `PickUp`, `Use` | one-hand reach and grab | `BaseNpc_PickingProductsUp_OnePick_02` (NPCs/Interactions) / `BaseNpc_PickingProductsUp_OnePick_02` (NewBaseMesh/Animations/Actions, montage `Ma_Npc_PickingProductsUp_OnePick_02_Montage`) / `Fe_PickingProductsUp_OnePick_02` |
| `PickUpLow`, `BagLitter` | bend to the floor | `NPC_Employee_PickingUpTrash` / `Ma_TrashPicking` / `Fe_TrashPicking` |
| `PutHigh`, `PutMid`, `PutLow` | restock a shelf | `NPC_Employee_ShelvesRestock_High/Mid/Low` / `Ma_Employee_ShelvesRestock_*` / `Fe_Employee_ShelvesRestock_*` |
| `Throw` (a drop too) | throw litter away | `GSS_NPCBase_ThrowingTrash` / `Ma_ThrowingTrash_00` / `Fe_ThrowingTrash_00` |
| `EmptyBin` | reach into a bin | `NPC_Employee_TrashCanEmptyStart` / `Ma_EmployeeEmptyTrash_Start` / `Fe_EmployeeEmptyTrash_Start` |
| `Scan` (loop) | cashier scanning | `NPC_Employee_ScannerLoop` / `Ma_Scanning_Loop` / `Fe_Scanning_Loop` |
| `Fuel` (loop) | nozzle held in a car | `BaseNPC_Fueling_IdleLoop` / `Ma_Fueling_Loop` / `Fe_Fueling_Loop` |

Each sequence plays alone through `PlaySlotAnimationAsDynamicMontage` in its montage's slot, never the montage itself, so montage notifies (which spawn the employees' broom, scanner or roller) don't run. Paths are in `core/sync/Gestures.cpp`; all of them are in the build 22000268 object dump.

- **Sending.** Each machine reads its own pawn every frame. `HandleActor` changing to a shared product or trash is a pickup, and leaving it a put-down if the item is gone within 0.2 s (a shelf took it), else a throw (`core::HandWatch`). The view pitch when the hand changes picks the height: below -35 degrees the floor (`PickUpLow`, `PutLow`), above 12 a high shelf (`PutHigh`). A rising `bLMBPressed` with `DisplayedActor` (`AGSSPlayerCharacter` 0x0A00, what the prompt shows) gives the rest (`core::click_gesture`): with the bag tool a small bin is `EmptyBin` and litter `BagLitter`; with empty hands or an item, anything that isn't a product, litter, bin, shelf, register, pump, nozzle, tool or person is `Use`. At most one gesture every 0.35 s (`core::GestureGate`); the rest are dropped. It goes out as `PlayerGesture` (35, reliable, `u8 sender`, `u8 gesture`, 1 to 9): a client to the host, which passes it on with `sender` set. Logged as `this player <gesture> (<class>)`.
- **Loops.** Scan and Fuel are never sent: `CheckoutWatch` already knows who is in a register minigame (`CheckoutEvent`) and who is fuelling (`FuelProgress`), so `station_gestures()` hands those players' puppets the loop. It stops with `Montage_Stop` when they leave, and a one-off plays out over it first.
- **Playing.** `PuppetGestures` picks the animation per skeleton and gesture once (loaded in the background, at most 2 s late or the gesture is dropped), plays a one-off once and a loop 1000 times, restarting a dropped loop at most once a second. The first time per skeleton and gesture it logs `player N's puppet <gesture>: plays '<anim>' in slot '<slot>' (skeleton '<skeleton>')`; later ones are verbose. A body with no fitting animation warns once (`... has no animation for '<gesture>': <each animation's skeleton>`), and one that refuses it too (`... can't play ...`).
- `game/players/BodyAnims` holds the skeleton read, the pick and the slot play that `ToolBodyAnim` and `PuppetGestures` share.

Hypotheses for the first test:
- `DisplayedActor` is the actor under the crosshair when the button goes down. If it is cleared on press, clicks give no `Use`, `EmptyBin` or `BagLitter`.
- A product put on a shelf is destroyed within 0.2 s of the hand emptying, so it reads as a put-down and not a throw. Trash a bin destroys on release reads as a put-down too.
- The sequences carry no notifies that spawn props on a puppet. Montage notifies are skipped, but a sequence's own (`ANS_NPCSpawnActorInHands_C`) would still run.
- Full-body sequences slide the feet if the player walks during one; the one-offs are short.

## Tools

**How they are held** (flow H.1 and H.3, bytecode of `PlayerCharacter_BP_C`). The tool wheel is `ECircularMenuChoice`: `HAND`, `BROOM`, `VACUUM_GUN`, `TRASH_BAG`, `INVENTORY`, `LOCKPICK`, `DECAL_SPRAYING_TOOL`, `JERRY_CAN`, `HAMMER`, `PAINTBRUSH`, `HANDHELD_PC`, `COMMUNICATION_DEVICE`, `CANNON`, `JUNKYARD_STORAGE`, `BASE_STORAGE`, `WRENCH`, `GUEST_BOOK`, `TRAY`, `RAG`, `PLUNGER`, `DIRTY_MONEY_BAG`. `PlayerCharacter_BP_C:SpawnTool(ToolChoice)` (body in `Spawn Tool Old`) calls `GSSPlayerCharacter:ClearHandleActor`, `GSSFunctionLibrary:LoadAssetIfNeeded`, `GSSPlayerCharacter:SpawnPlayerItem(ItemClass, AsPublic, SpawnTransform)`, `Actor:K2_AttachToComponent` and `SetHandleActor`. So:
- A tool is **never placed in the level**. Each player's game spawns its own on demand (a runtime `_2147...` name, no stable path), attached to the hand and held as `HandleActor`, not kept in an inventory slot.
- Putting it away destroys it (`BigTrashBag_BP_C:ReceiveDestroyed`, then `SetHandleActor(NewHandleActor=None)`, flow H.3).
- No trace shows a tool dropped or thrown; only products and trash leave the hand that way *(hypothesis: `Item:UseItem` on an `AKeyItem` never releases it)*. If one did, `ToolCarry` just stops showing it.

**Why the copies are mesh-only.** A tool actor runs game logic on whatever machine spawns it:
- `BigTrashBag_BP_C:ReceiveBeginPlay` creates an objective marker on every bin (`GSSFunctionLibrary:CreateObjectiveMarker`, 3.267 s in flow H).
- `KeyItem:BeginPlayDelayed` adds the key hint widgets (`WBP_KeyBindedAction`, `WBP_PressInTutorial`).
- `PaintBrush_BP_C:ReceiveBeginPlay` creates `PaintBrushWidget` and adds it to the viewport.
- Tools take input themselves: `BigTrashBag_BP_C:InpActEvt_LPM_K2Node_InputActionEvent_0` (3.701 s, flow H) and `Picklock_C:InpActEvt_LPM_K2Node_InputActionEvent_0`.

A real copy would put markers and widgets on the other player's screen and could act on that player's clicks, so no tool class passes through item sync.

| Tool (native class) | What using it changes | Needs its own handling in |
|---|---|---|
| Trash bag (`ABigTrashBag`, `BigTrashBag_BP_C`) | Empties a small bin (`TrashBin:EmptyTrash`, a new `Trash_FinalProduct_C`), bags loose litter (`AddNewTrash`, `FlyToBag`) | `maintenance.md`: the new bag goes through litter sync; bin capacity is not synced |
| Broom (`ABroom`) | Sweeps dirt decals, nudges loose trash | `maintenance.md`, `tools.md` |
| Vacuum gun (`AVacuumGun`) | `PullTrash`, cleans decals, empties bins | `maintenance.md`, `tools.md` |
| Jerry can (`AJerryCan`) | Fuels a car (`SnapToFuelEnterAndFueling`, `SetFuel`) | `fuel.md`, `vehicles.md`, `tools.md` |
| Hammer (`AHammer`) | Build mode: moves placeables, walls, floors and queue points | building (`building.md`) |
| Paint brush (`APaintBrush`, `PaintBrush_BP_C`) | Wall paint | `maintenance.md` (wall paint, graffiti) |
| Airbrush (`ADecalSprayingTool`, `DecalSprayingTool_BP_C`) | Stickers (`ADecalToPaint`) | `tools.md` (airbrush stickers) |
| Lock pick (`APicklockBase`, `Picklock_C`) | Lock picking; `Picklock_C:CalcChanceToOpenMask` and `RandomFloatInRange` roll the chance | `customers.md` (trunks) |
| Handheld PC (`AHandheldComputer`), laptop (`ALaptop`) | Open the PC screens | `orders.md` |
| Communication device, cannon, wrench (`AJunkyardWrench`), guest book (`ARVGuestBook`), tray, rag, plunger (`ASD_Tool_*`), shovel (`AShovel`) | DLC maps and side activities *(hypothesis)* | not mapped |

Things held that are not `AKeyItem` and so not tools here: the fuel nozzle (`NozzleShare`, `fuel.md`), the pallet (`PalletCarry`, `orders.md`), products and trash (item sync above), `APickableTool` (the junkyard multitool, a plain `AActor`), and props that only employees hold (`EmployeeBroom_C`, `PaintRollerNPC_Bp_C`, `Employee_Scanner_C`).

**What a puppet shows in its hands.** Puppets have no hand attachment of their own (`PuppetManager`). Products and trash are the real actors following the holder's streamed pose, so they float where the holder's hand is rather than on the puppet, and the two streams can drift apart by a frame or two. The pallet (`PalletCarry`) and the nozzle (`NozzleShare`) are plain copies placed from the puppet or the holder's stream. Tools (`ToolCarry`) are the only copies placed at the puppet's right hand bone (position only, see "Implemented: tools in hand").

**Puppets and the player's body** (`game/players/PuppetCollision`, local only, no wire change). Players can't walk through each other's puppets.
- **What the game uses** (`research/extracted/Game/Blueprints/PlayerCharacter_BP.json`, build 22000268): the player's `CollisionCylinder` is the `Pawn` object type with a custom profile that ignores `Visibility` and `PhysicsBody` and blocks `PlayerCollision`. Its mesh ignores `Pawn`, `Visibility` and `Vehicle`. The `CharMoveComp` has `bEnablePhysicsInteraction` off. The interaction trace is by object type (`GetTraceTypes`): `DefaultTraceTypes` are `ObjectTypeQuery7`, `15`, `13`, `5` and `17`, and `TraceTypesWithHandleActor` `7`, `15` and `13`. `ObjectTypeQuery3` (`Pawn`) is in neither. Quest zones (`BP_QuestZone`) overlap every channel, `Pawn` included.
- **The puppet.** The blocking body is the character `Mesh` when its skeletal mesh has a physics asset (customers use `NPC_Base_PhysicsAsset`), so a player bumps into the torso, limbs and head as they move with the animation instead of a cylinder around them. Without one it is the capsule, narrowed to 22 cm, about the torso's half width. A first version used the capsule at the local player's radius, and two of those meet at twice that, which felt like an invisible box. Every other primitive component gets `NoCollision`: the capsule (with the mesh), body parts, hat, shadow caster and `Dialog3D`. The body is the `Pawn` object type, `QueryOnly`, ignores every channel but `Pawn` (blocked), has overlap events off and `CanCharacterStepUpOn` set to no, so the player doesn't step up onto a foot. Physics bodies, vehicles, foot IK, the camera and every trace channel pass through it. The player's object-type trace never looks for `Pawn`, and no trigger sees it. Since it never simulates, it can't push anything. The log says which shape a puppet got: `'Name' blocks other players with its body's shape` (or `a capsule as wide as its body`).
- **Moves** are still `K2_SetActorLocationAndRotation` with no sweep and teleport, so a puppet never gets stuck. Lag can put a puppet inside the local player, and the player's movement would then push them out in one jump. So once the player's capsule overlaps a 22 cm capsule around the puppet by more than 5 cm the body turns off, and it turns on again when the overlap is 1 cm or less (`core::puppet_blocks`). With verbose logging, each change logs `player N's puppet blocks you` or `... is inside you; you pass until apart`.
- **Off** while the player drives (`PuppetSeat`, or a driver whose puppet could not be seated), and for the fallback cube.
- **Customers.** Host customers walk into a client's puppet as they walk into the host. On a client, customers are teleported replicas and are not moved by it. AI cars react only if their stop traces include `Pawn` (the object types in `Stop_C` and `BTT_Drive_C` aren't in the dumps).

## Open questions / next traces

- [ ] **Two-player test of held items.** Take a product off a shelf on each side, carry it, drop it, throw it, pick up the other player's, put one back on a shelf, and both grab one lying product at once. Confirms the hypotheses above; the `[GSSCoop/items]` lines show each step.
- [x] **Trash into a bin.** Credited inside `Item:UseItem` from an overlap that exists at release (flow G). The prologue item was not destroyed.
- [x] **Normal trash into a bin.** The bag (flow H) is credited at release too. `TrashBin:EmptyTrash` spawns a `Trash_FinalProduct_C`.
- [x] **Is `UpdateTrashBinCapacity` double-counted?** Yes, twice in one frame for one bag (H.5 and I.6). Sync the resulting capacity, not the calls.
- [x] **Native handle change.** `OnHandleActorUpdated` fired on every path traced (see "Handle changes"); native paths set the field in C++ without a visible `SetHandleActor`.
- [x] **Plain drop vs throw.** There is no drop input; LMB is `UseItem(Throw=False, AimingTime=0)` (use on the target, nothing without one) and RMB release is `UseItem(Throw=True, AimingTime=hold)`; a tap gave 0.083 (flow J). `ReleaseHeldItem` is the pallet's (`LiftBox_C`).
- [x] **Placing a product on a shelf.** `Item:UseItem(Throw=False)` on the product, then the shelf's `00_Stand_C:SimpleInteraction` / `Item:SimpleInteraction`; the handle clears, the actor goes away and the shelf's `ItemInventory` count rises (flow I, `shop.md`). Synced by `ShelfShare`.
- [x] **Opening a box.** No product boxes in this version. The only `AItemBox` subclasses in play are the truck crate, the pallet and the register basket (`orders.md`).
- [x] **Using the register.** Covered by `shop.md` flow D and shipped in `game/shop/StationLocks` and `game/shop/checkout/`. `ACashShop:OnHandleItem` is the minigame's belt grab.
- [x] **`GetCurrentUser` with no backing field.** It returns `Waypoints[0]`, the customer at the head of the queue (`shop.md`, from the exe). The player using a station is `bMinigameActive` / `PistolUser` / `UTaskBase.Assistant`.
- [x] **Physics calls.** All native; no Blueprint calls them (see "From the bytecode").
- [x] **Parameter values.** Recorded in the probe trace: `UseItem(Throw, AimingTime)`, `OnHandleActorUpdated(Actor)`, `SetHandleActor(NewHandleActor)`, `UpdateTrashBinCapacity(TrashCapacity, IgnoreLimit)`.
- [x] **Identity check.** Two instances on the same save: all 3786 level-placed actor names match. The ~330 differences per side are runtime spawns (`_2147...` suffix), which need ids from the host.
- [x] **A released item until it rests.** There is no rest call (flow J): `HandleLanding`, `GetProductLanded` and `SetThrowStatus` never fire, and `DeactivatePhysicsOnTimer` repeats every few seconds while the item lies there. Trash adds `ReceiveHit` while it bounces. A dropped or thrown product stayed in the world for the 28 s to the end of the trace. Still open, needs a CoopProbe read: how long an item keeps moving, and whether `AItem.OwnerCharacter` clears on release.
- [x] **Small litter into a small bin.** `Trash_Paper_2_C` into `Trashcan_BP2` is credited inside `Item:UseItem` at release, with `UpdateTrashBinCapacity(25)` twice like the bag (flow J.7). No destroy within 3 s; whether small litter is removed later is unconfirmed.
- [ ] **Sweep on both bodies.** One player sweeps with the broom while the other watches, then the other way round (the two puppets usually have different bodies). Each viewer should log `player N's puppet plays '...' in slot '...' (skeleton '...')`, the loop matching the skeleton, and see the body sweep; no second broom should appear in the puppet's hand.
- [ ] **Interaction animations.** One player picks up from a shelf and from the floor, puts back high, middle and low, throws, empties a bin and bags litter with the bag tool, opens a door, scans at the register and fuels a car while the other watches; then swap (the bodies differ). Each action logs `this player ...` on the actor and, the first time per gesture, `player N's puppet ...: plays ...` on the watcher.
- [ ] **Two-player test of tools.** Each player takes the broom, the bag tool, the jerry can, the hammer and the vacuum gun from the wheel, walks and looks up and down, then puts it away. The other should see the tool in the puppet's right hand, the bag animated, and see it go. The `[GSSCoop/items]` lines name each tool, the hand bone and each copy's animation; tune the hold table from them.
- [ ] **Can a tool be dropped or thrown?** RMB with each tool in a GSSTracer run with `Item:UseItem` under `[Params] Functions`; watch whether `HandleActor` clears while the tool actor lives.
- [ ] **Dump the tool Blueprints.** `scripts/dump-game.ps1 -Full` while holding each tool, so their BP classes and bytecode (BeginPlay, input) are in the dump.
- [ ] **Trace:** thrown trash hitting a customer from a client. Which machine runs `OnAiCharacterOverlap` and the damage, and does the customer react on both?
- [ ] **Trace:** a long arc throw that only reaches `Container_BP_2` in flight. Is it credited later (from the `Box` begin-overlap or `HandleLanding`) instead of inside `UseItem`?

### Deferred

- **Throw record and `OnPlayerThrowed`:** only the throw widgets read them, and the record is saved with the host's world. Cosmetic.
- **Dirt meter** (`Dirty_Widget_C:OnDirtyLevelUpdated_Event_0`): a UI handler of `GSSGameState.OnDirtyLevelUpdated`. The dirt level follows the trash and decal actors, which `maintenance.md` syncs.
- **`HandleActorInventory`** and `PhysicsHandleComponent`: nothing traced or in bytecode uses them.

## Sources

- Traces: `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (216 unique functions), `2026-12-01_trash-throw-into-container.log`, `2026-12-01_trash-bag-empty-bin-throw-container.log`, `2026-12-01_probe-reads-shelf-trash-time.log` (parameters), `2026-12-02_item-drop-throw-litter.log` (parameters)
- Headers: `research/dumps/build-22000268/CXXHeaderDump/GSS2.hpp`: `AItem`, `AProduct`, `AGasStationProduct`, `AKeyItem` and its subclasses, `ECircularMenuChoice` (`GSS2_enums.hpp`), `AItemBox`, `ATrashItemBase`, `ATrashBin`, `AInteractableActor`, `AInteractableBuilding`, `IInteraction`, `IInteractionInfo`, `UInteractionDefines`, `UGSS_InteractionManager`, `UGSS_PlayerOverlay`, `AGSSCharacterBase`, `AGSSPlayerCharacter`, `AGSSGameState`, `UInventoryComponent`, `FItemStruct`, `FSlotStruct`, `FGameStateSave`, `ACashShop`
- Bytecode (`research/dumps/build-22000268-full/bytecode/`): `PlayerCharacter_BP_C`, `Picklock_C`, `PaintBrush_BP_C`, `BP_Sponge_C`, `EmployeeBroom_C`, `00_TrashItem_C`, `Trash_FinalProduct_C`, `TrashBin_Base_BP_C`, `TrashBinSmall_BP_C`, `Container_BP_C`, `GoToGarbage_C`, `Employee_Cleaning_C`, `FuelPistol_C`, `SupBox_BP_C`, `LiftBox_C`, `DE_Base_C`, `Dirty_Widget_C`, `GSS_ThrowMiniGame_WBP_C`, `ThrowMiniGame_Score_WBP_C`
- Related: `docs/systems/shop.md`, `fuel.md`, `orders.md`, `maintenance.md`, `customers.md`, `docs/protocol.md`
