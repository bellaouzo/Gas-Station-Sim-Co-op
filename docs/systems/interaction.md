# Interaction & held items

> **Status:** draft.
> **Sources:** `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log`, `research/traces/2026-12-01_trash-throw-into-container.log`, `research/traces/2026-12-01_trash-bag-empty-bin-throw-container.log` (GSSTracer), dump build `research/dumps/build-22000268`.

## Summary

Every hands-on action goes through one interface. The player looks at an actor (`IInteraction:CanBeInteractable` / `DisplayInteractionInfo`), left-clicks it (`SimpleInteraction`), and the actor may become the player's **handle actor** (`AGSSCharacterBase.HandleActor`), meaning what they currently hold or use. Held items are then used or thrown (`UseItem`) and fly as physics props until they land, maybe in a trash bin. Every other system builds on this, so co-op needs three things from it:
- per-object ownership locks, so two players can't grab the same item or pump,
- held-item display on remote puppets,
- a physics transform stream for thrown items, with the outcome (for example "landed in bin") decided by the host.

## Classes

| Class | Kind | Role |
|---|---|---|
| `IInteraction` (`/Script/GSS2.Interaction`) | native interface | `SimpleInteraction(Pawn, Prim)`, `AlternativeInteraction`, `UseItem(Pawn, bool Throw, float AimingTime)`, `CanBeInteractable`, `DisplayInteractionInfo`, `DisableInteractionInfo`, `ShowTooltip`, `GetInteractiveTransform`, `GetPathPoint` |
| `IInteractionInfo` | native interface | `GetInteractionName` (prompt text) |
| `UInteractionDefines` | native | `GetAxisMappings`, `GetAllInputs`: input mapping helper, no gameplay state |
| `AItem` | native | Base of every interactable: implements the `IInteraction` set plus `SetItemPhysic(bIsSimulatedPhysic)`, `LockItemFromQuest`, `EditItemHandled` |
| `AProduct : AItem` | native | Pickable/throwable prop: `PickUpProduct(Pawn)`, `PickUpProductInternal`, `SetThrowStatus`, `HandleLanding`, `GetProductLanded`, `BeginOverlapOnTrash`, `ActivatePhysicsOnObjectForFewSeconds`, `DeactivatePhysicsOnTimer`, `DestroySelfYolo` |
| `AGasStationProduct : AProduct` | native | Shop goods; adds no members |
| `AKeyItem : AItem` | native | Tools and keys (`AJerryCan`, `ALaptop`); `KeyItemDescription`, `BindWidget` |
| `AItemBox : AItem` | native | Box with its own `UInventoryComponent* InventoryComponent` |
| `ATrashItemBase : AProduct` | native | Trash: `SphereOverlap`, `bTrashFinalProduct`, `bBeingCleaned`, `TimedDestroyTrash(DestroyDelay)`, `SendGoogleAnalyticsDataAboutTrashClear` |
| `00_TrashItem_C` (`/Game/Blueprints/Items/TrashItems/00_TrashItem`) | BP | Trash base BP: `SimpleInteraction`, `UseItem`, `ReceiveHit`, `FlyToBag(ABigTrashBag*)`, `OnAiCharacterOverlap`; fields `CanHit`, `StartLocation`, `Trashbag`. Traced instance class: `TrashItem_PrologueTrash_C` |
| `AInteractableActor : AItem` | native | Stations (pump, register...): `GetCurrentUser`, `GetCurrentEmployee`, queue (`AddToQueue`, `LeaveQueue`), `AddEmployee`, `bCanEmployeeUse`, `CurrentActorLevel` |
| `AInteractableBuilding : APlaceableActor` | native | Buildings (**not** an `AItem`): `BuildingState`, `bIsBuildingOpen`, `OnCustomerArrived` / `OnCustomerServed` |
| `ATrashBin : AInteractableBuilding` | native | `CurrentCapacity`, `SingleTrashMax`, `MaxCapacity`, `bIsFullTrashBin`; `UpdateTrashBinCapacity`, `UpdateThrowDistance(Product)`, `OnTrashBinCapacityUpdated`, `EmptyTrash` |
| `TrashBin_Base_BP_C` → `TrashBinSmall_BP_C` → `TrashBinSmall_In_C` | BP | Bin chain: `Box` overlap event, `OnOnverlapedActor(Actor)`, `Product` field; small bin adds `DirtyTrigger`, `SimpleInteraction`, `EnableCollision` |
| `AGSSCharacterBase` | native | Holds `HandleActor`, the inventories and `SetHandleActor` / `GetHandleActor` (see State) |
| `AGSSPlayerCharacter` → `PlayerCharacter_BP_C` | native → BP | Input and tracing: `PlayerTraceLine`, `ReleaseHeldItem`, `ClearHandleActor(bClearConstructorModeLeftovers)`, `GetIsHandleActorEqualBYClass` / `BYSoftClass`, `GetIsHandleActor_Product` / `_KeyItem`, `SpawnPlayerItem`; BP adds `ForceTraceLine`, `Action_LPM_*` / `Action_RPM_*`, `SD Try To Use Item On Human Base` |
| `UGSS_InteractionManager` → `GSS_InteractionManager_WBP_C` | native → BP widget | HUD prompts: `OnHandleActorUpdated(Actor)`, `HoldedInteractionStart` / `End`, `TrashBinMarkers` (`AObjectiveMarker*` array) |
| `UGSS_PlayerOverlay` → `GSS_PlayerOverlay_WBP_C` | native → BP widget | `UpdateHandleActor(Actor)` |
| `UInventoryComponent` | native | `Slots` / `NotFoundItems` (`TArray<FSlotStruct>`), `CurrentCapacity`, `MaxCapacity`, `bIsPlayerStateInventory`, `OnInventoryUpdated`; `AddSoftItem`, `RemoveSoftItem`, `ExportInventoryItems` |
| `APickUpItem_Base_C` | BP (`AActor`) | World pickup that grants `ItemClass` (`TSoftClassPtr<AItem>`), gated by `RequiredGameplayTag`; not in this trace |

`ACashShop` also has `OnHandleItem(HandleActor)`, so the register reacts to what the player holds (hypothesis: scanning a held product).

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AGSSCharacterBase.HandleActor` (0x0520) | `AActor*` | What the player holds or uses (product, pistol, tool) | pickup, throw/use, pistol take/put |
| `AGSSCharacterBase.OnHandleActorUpdated` (0x0510) | delegate `HandleActorUpdate(Actor)` | Broadcast on each handle change; the HUD widgets are bound to it (hypothesis, from the call tree) | with `HandleActor` |
| `AGSSCharacterBase.HandleActorInventory` (0x04F8) | `UInventoryComponent*` | Inventory tied to the held actor (hypothesis: a stack carried in the hands) | unknown |
| `AGSSCharacterBase.ItemInventory` / `AirplaneItemInventory` / `CollectiblesItemsInventory` | inventories | Personal inventories | add/remove |
| `AGSSPlayerCharacter.HandlePoint` / `HeldGrinderPoint` | `UArrowComponent*` | Attach points for held items | static |
| `AGSSPlayerCharacter.PhysicsHandleComponent` | `UPhysicsHandleComponent*` | Physics-handle grab (hypothesis: heavy or dragged props) | grab/release |
| `AGSSPlayerCharacter.TraceTypesWithHandleActor` / `DefaultTraceTypes` | object type arrays | Trace channels switch while holding (bins become targets) | handle change |
| `AItem.OwnerCharacter` (0x02D0) | `AGSSCharacterBase*` | Character owning/holding the item (hypothesis) | pickup / release |
| `AItem.PlayerHandlPoint` | `FTransform` | Offset of the item in the hand | static per class |
| `AItem.ItemStruct` | `FItemStruct` | Texture, Price, Name, ItemSize, Capacity, Description. **No ID field** | static |
| `AItem.IsPublic`, `bIsGhost`, `bIsLockedFromQuest` | bool | Public vs player-owned, placement ghost, quest lock | spawn / quest |
| `AProduct.bIsPickable`, `bAllowInteraction` | bool | Pickup gates (`GetAllowInteraction` is checked on pickup) | `SetAllowInteraction` |
| `AProduct.ThrowMultiplier` | float | Throw force scale | static |
| `ATrashItemBase.bBeingCleaned` | bool | Claimed by a cleaner (hypothesis: employee) | `SetBeingCleaned` |
| `ATrashBin.CurrentCapacity`, `bIsFullTrashBin` | float, bool | Bin fill | trash in / `EmptyTrash` |
| `UInventoryComponent.Slots[]` | `FSlotStruct` | `ItemClass` (soft class), `QuantityItem`, `Row` (data-table row), `Price`, ... | add/remove |
| `AGSSGameState.TotalTrashItems` / `HouseTrashItems` / `ToiletTrashItems` | `TArray<ATrashItemBase*>` | Live trash registry | trash spawn / dispose |
| `AGSSGameState.ThrowDistanceRecord`, `OnPlayerThrowed` | float, delegate `PlayerThrow(IsNewRecord, ThrowedActor)` | Throw stat | throw (not seen in trace) |

`AInteractableActor` has **no current-user field**, so `GetCurrentUser()` must derive the user from elsewhere. For the pump that is probably the pistol's holder (hypothesis).

## Flow

These are from trace 1, 0-12 s. Trash: `TrashItem_PrologueTrash_C`, items `TrashItem37`, `31` and `17`. Bins: `TrashBinSmall_In_C` `Trashcan_BP2` and `Trashcan_BP_18`.

**A. Look at trash (0-1.3 s, every frame, muted above 15 calls/s)**
1. `GSSPlayerCharacter:GetIsHandleActorEqualBYClass` ×3 (N): what am I holding?
2. `00_TrashItem:DisplayInteractionInfo` (S) → `00_TrashItem:CanDisplayInteractionInfo` (S) → `Item:DisplayInteractionInfo` (N)
3. `Item:CanBeInteractable` (N) → `Product:GetInteractionName` (N) → `Interaction_Info_WBP:SetImageVisibility`, `WBP_KeyBindedAction:UpdateKeyInfo` (S). This is local UI. The per-frame trace itself never shows up (hypothesis: native tick calls `PlayerTraceLine` directly).

**B. Pickup (1.300 s, LMB)**
1. `PlayerCharacter_BP:InpActEvt_LPM_…_10` / `_18` (S) → `Action_LPM_Pressed` (S) → `ForceTraceLine` (S)
2. `Product:GetAllowInteraction` (N): the pickup gate
3. `00_TrashItem:SimpleInteraction` (S) → `Item:SimpleInteraction` (N)
4. `GSS_PlayerOverlay:UpdateHandleActor` (N) and `GSS_InteractionManager:OnHandleActorUpdated` (N): the handle actor is now the trash
5. `ObjectiveMarker_BP:ReceiveBeginPlay` ×6 (S): trash-bin markers (`TrashBinMarkers`) appear; then `GSS_ThrowMiniGame_WBP:CustomEvent_0`, `Dirty_Widget:OnDirtyLevelUpdated_Event_0`
6. `Item:DisableInteractionInfo` on `Container_BP`s; the bins now poll `TrashBinSmall_In/BP:DisplayInteractionInfo` + `CanBeInteractable` every frame
7. `Product:BeginOverlapOnTrash` (N) fires **while the item is still held** (1.300, 1.350, 1.533 s), so overlap alone is not disposal
8. `Action_LPM_Released` (1.401 s)

`GSSCharacterBase:SetHandleActor` does **not** appear for the trash pickup. The widget callbacks are the only visible sign of the change (hypothesis: native `Item:SimpleInteraction` sets the field or calls `SetHandleActor` in C++ without ProcessEvent).

**C. LMB while holding (2.867 s):** `Action_LPM_Pressed` → `00_TrashItem:UseItem` (S) → `Item:UseItem` (N). There's no handle change and no visible effect (hypothesis: `Throw=false`, a no-op for trash).

**D. Throw (3.384-3.450 s, RMB)**
1. `InpActEvt_RPM_…_20` → `Action_RPM_Pressed` → `ThrowMiniGameOverlay:Construct` / `SetText` every frame (aim charge, local UI)
2. `ThrowMiniGameOverlay:Andrzej` → `WBP_ThrowMinigame:Destruct` → `InpActEvt_RPM_…_21` → `Action_RPM_Released`
3. `PlayerCharacter_BP:SD Try To Use Item On Human Base` (S): first tries to use the item on an NPC
4. `00_TrashItem:UseItem` (S) → `Item:UseItem` (N) (hypothesis: `Throw=true`, `AimingTime` = RMB hold)
5. `UpdateHandleActor` + `OnHandleActorUpdated` (handle cleared) → `ObjectiveMarker_BP:ReceiveDestroyed` ×6 → `GSS_ThrowMiniGame_WBP:CustomEvent_0`

**E. Flight and landing (3.800-6.0 s)**
1. `Product:BeginOverlapOnTrash` (3.800 s, N)
2. `00_TrashItem:ReceiveHit` (S), repeated 3.867-4.25 s and then muted (bounces); each comes with `Dirty_Widget:OnDirtyLevelUpdated_Event_0`
3. `Product:HandleLanding` ×4 (6.000-6.017 s, N) on `TrashItem5_2`, which is **not** a thrown item (hypothesis: a resting item knocked by the second throw settles)

There are no `ATrashBin` / `TrashBin_Base_BP` / `UpdateTrashBinCapacity` / `TimedDestroyTrash` / `FlyToBag` calls anywhere in the trace. None of the three throws (3.450, 5.601, 8.184 s) went into a bin (hypothesis), so **the disposal path is unobserved**.

**F. Station use: fuel pump (10.834 s; details in `fuel.md`)**
1. `ForceTraceLine` → `FuelStation_Bp:SimpleInteraction` (S) → `Item:SimpleInteraction` (N)
2. `InteractableActor:GetCurrentUser` ×2 (N): is the pump free?
3. `FuelPistol:PistolUse` (S) → **`GSSCharacterBase:SetHandleActor`** (N) → `UpdateHandleActor` / `OnHandleActorUpdated` → `FuelStation_Bp:OnPistolUserchanged` → `PistolUserChanged` → `TaskBase:StartAssistant`
4. `GetCurrentUser` is then polled every frame (muted)
5. Put back (11.501 s): `PistolUse` → `PutDownPistol` → `SetHandleActor` → `PistolUserChanged` → `TaskBase:StopAssistant`

So `SetHandleActor` is visible when a BP calls it (pistol), but invisible on the native trash path.

**G. Trash into a container (trace `2026-12-01_trash-throw-into-container.log`)**

The player holds `TrashItem37` (`TrashItem_PrologueTrash_C`) next to the big `Container_BP_2` (a `TrashBin_Base_BP_C`), aims with RMB (1.817 s) and releases (2.950 s).
1. (2.700-2.767, **while still held**) `TrashBin_Base_BP:Box` begin-overlap → `Container_BP:OnComponentBeginOverlap` (S), and `Product:BeginOverlapOnTrash` (N) on the item. Then `00_TrashItem:ReceiveHit` bounces (2.817-2.867). The held item already touches the bin before release.
2. (2.950) `Action_RPM_Released` → `SD Try To Use Item On Human Base` → `00_TrashItem:UseItem` (S) → `Item:UseItem` (N) →
   - `GSS_PlayerOverlay:UpdateHandleActor` + `GSS_InteractionManager:OnHandleActorUpdated` (the handle clears; again no `SetHandleActor`)
   - `ObjectiveMarker_BP:ReceiveDestroyed` ×6 (the bin markers go away)
   - **`TrashBin_Base_BP:OnOnverlapedActor` (S) → `TrashBin:UpdateTrashBinCapacity` (N) → `Container_BP:OnTrashBinCapacityUpdated` (S)**, then `TrashBin:UpdateThrowDistance` (N) → `ThrowMiniGame_Score_WBP:Construct` / `AchievementCheck` (the throw score popup).
   So the bin is credited **synchronously inside `UseItem`**, from an overlap that already exists at release, not from a later landing.
3. (3.217) `Container_BP:OnComponentEndOverlap`; (4.284) `Product:DeactivatePhysicsOnTimer`: the item comes to rest.
4. **No destroy call follows** (`TimedDestroyTrash`, `DestroySelfYolo`, `FlyToBag`, `K2_DestroyActor` are all absent). At 5.167 the same `TrashItem37` is picked up again (`Product:GetAllowInteraction` → `00_TrashItem:SimpleInteraction` → `OnHandleActorUpdated` → `ObjectiveMarker_BP:ReceiveBeginPlay` ×6).

**Reading:** for prologue trash, the bin counts the throw (capacity and score) but the item survives *(hypothesis: prologue trash is quest-scripted; normal trash may be destroyed on a timer)*. The bin capacity change is the authoritative event to sync.

**H. Trash bag: empty a small bin, throw the bag into the container (trace `2026-12-01_trash-bag-empty-bin-throw-container.log`, level 2 save)**
1. (3.267) Tool radial menu → `PlayerCharacter_BP:SpawnTool` → **`GSSPlayerCharacter:SpawnPlayerItem`** (N) → `BigTrashBag_BP_C:ReceiveBeginPlay` / `BigTrashBag:RefreshMesh`, then `OnHandleActorUpdated` and `KeyItem:BeginPlayDelayed`. Tools are **actors spawned on demand** and held as the handle actor.
2. (3.701) LMB with the bag on `Trashcan_BP2` (a `TrashBinSmall_BP_C`): `BigTrashBag_BP_C:InpActEvt_LPM` → `TrashBinSmall_BP_C:SimpleInteraction` → **`TrashBin:EmptyTrash`** (N) →
   - `TrashBinSmall_BP_C:OnTrashBinCapacityUpdated` (the small bin is now empty)
   - **spawns a `Trash_FinalProduct_C`** (the full bag; `00_TrashItem_C` subclass) → `Product:ActivatePhysicsOnObjectForFewSeconds` → `Dirty_Widget:OnDirtyLevelUpdated`.
   The same press also runs `Item:UseItem` on the bag tool.
3. (4.434) The empty bag tool is put away: `HandleOpeningOfToolMenu` → `BigTrashBag_BP_C:ReceiveDestroyed` / `ClearPointers` → **`GSSCharacterBase:SetHandleActor`** (N) → `OnHandleActorUpdated`.
4. (6.096) Pick up the full bag: `Product:GetAllowInteraction` → `00_TrashItem_C:SimpleInteraction` → `Item:SimpleInteraction` → `OnHandleActorUpdated`.
5. (8.663) RMB release next to `Container_BP_2`: `00_TrashItem_C:UseItem` → `Item:UseItem` → `OnHandleActorUpdated` → `TrashBin_Base_BP:OnOnverlapedActor` → **`TrashBin:UpdateTrashBinCapacity`** → `Container_BP:OnTrashBinCapacityUpdated` → `UpdateThrowDistance` (score popup). The bag's `Box` begin-overlap in the same frame **runs `UpdateTrashBinCapacity` a second time, and both calls count** (see Open questions).
6. (8.713-9.196) `Product:DeactivatePhysicsOnTimer`, bounces (`ReceiveHit`), then `Container_BP:OnComponentEndOverlap`: the bag left the container's box. The recording ends at 9.33 s with the bag **still not destroyed**.

**Reading:** disposal is credited at release, the same as Flow G. Emptying a bin spawns a new trash actor, which co-op must treat as a host-spawned entity.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `GSS_InteractionManager:OnHandleActorUpdated` (or `GSS_PlayerOverlay:UpdateHandleActor`) | post | **Main held-item signal.** It fired on every change in the trace (pickup, throw, pistol). Read `AGSSCharacterBase.HandleActor`, then send `HoldChanged`. It exists only for the local player (HUD widget) |
| `Item:SimpleInteraction` | pre | Interaction gate. Look up the target's lock: free → allow and send `InteractRequest`; held by another player → block |
| `Product:GetAllowInteraction` | post | Force `false` when another player holds or locks the item, so the BP refuses pickup by itself (hypothesis: cleaner than suppressing `SimpleInteraction`) |
| `Item:CanBeInteractable` | post | Hide the prompt on objects locked by another player |
| `Item:UseItem` | pre + post | Pre: capture `Throw` / `AimingTime`. Post: if the handle was cleared, sample the item's position and velocity, then send `ItemReleased` |
| `GSSCharacterBase:SetHandleActor` | pre | Catches BP-driven handle changes (pistol) with the new actor as a param. Not enough alone, because the native trash path skips it |
| `Product:BeginOverlapOnTrash` | post | Candidate bin contact. Ignore while held (it fires then too); only a released item may raise `DisposeClaim` |
| `Product:HandleLanding` | post | Item at rest: send the final `ItemRest` and stop the stream |
| `TrashBin_Base_BP:OnOnverlapedActor` → `ATrashBin:UpdateTrashBinCapacity` | post | **Traced** (inside `Item:UseItem`, for an item already overlapping the bin at release). Host: broadcast `TrashBinCapacity(binId, capacity, full)` and `TrashDisposed`. Clients: suppress, apply the host value |
| `ATrashItemBase:TimedDestroyTrash` / `Product:DestroySelfYolo` | post | Item removal after disposal: **not seen** for prologue trash (the item survived). Still to confirm for normal trash |
| `InteractableActor:GetCurrentUser` | post | Polled every frame, so don't hook it for sync. Its return value could be overridden to report a remote user as busy (hypothesis) |
| `PlayerCharacter_BP:Action_RPM_Pressed` / `ThrowMiniGameOverlay:*` | n/a | Local UI only; never synced |

As a fallback for the invisible native path, compare `HandleActor` (0x0520) on the local pawn once per game-thread tick.

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Who may pick up / use object X (lock) | host (first request wins) | Predict the pickup locally, send `InteractRequest`; on `denied`, call `ClearHandleActor` and snap the item back |
| What each player holds | owning player reports, host validates and relays | Apply `HoldChanged` to puppets: attach a visual copy of the item class to the puppet |
| Station current user (pump, register) | host lock table | Treat `LockChanged` as truth and block interaction while another player holds the lock |
| Thrown item trajectory | the thrower simulates physics (hypothesis: hides latency); host relays | Others set the item kinematic (`AItem:SetItemPhysic(false)`) and interpolate `ItemTransform` |
| Final rest transform | thrower reports `ItemRest`, host commits | Snap to it and re-enable local physics only if they pick it up |
| Item landed in bin / trash disposed | **host** | A client's bin overlap is only a `DisposeClaim`. Suppress local destroy and capacity change until `TrashDisposed` arrives |
| Bin capacity, `EmptyTrash`, full state | host | Apply `CurrentCapacity` from `TrashDisposed` |
| Trash spawning (customer litter) | host (see `customers.md`) | Suppress local spawn, spawn from host message |
| Dirty level from `ReceiveHit` / pickup | host (hypothesis: the dirt meter is shared station state) | Suppress local updates once identified |
| Throw record (`ThrowDistanceRecord`) | host | Display only |
| Prompts, outlines, trace line, throw minigame, bin markers | local | Run normally |

## Sync design (draft)

**Object identity comes first.** `FItemStruct` has no ID. Two classes of object need IDs:
- **Level-placed actors** (`TrashItem37`, `Trashcan_BP2`, `FuelStation_Bp_2`): use the object path name as a stable key. Confirmed: two instances on the same save had identical names for all 3786 level-placed actors.
- **Runtime-spawned actors** (names like `…_C_2147479757`): the host assigns a `u32 netId` and broadcasts it with the class path.

Messages below use `u32 netId` for both. Type numbers are still to be assigned.

| Message | Dir | Channel | Fields |
|---|---|---|---|
| InteractRequest | C→H | reliable | `u8 seq`, `u32 targetNetId`, `u8 verb` (simple / alternative / use) |
| InteractResult | H→C | reliable | `u8 seq`, `u8 result` (ok / locked / gone), `u8 holderId` |
| LockChanged | H→all | reliable | `u32 objectNetId`, `u8 userId` (0xFF = free) |
| HoldChanged | owner→H→all | reliable | `u8 playerId`, `u32 itemNetId` (0 = empty hands), `str classPath` (for the puppet's visual copy) |
| ItemReleased | owner→H→all | reliable | `u8 playerId`, `u32 itemNetId`, `u8 thrown`, `f32 aimingTime`, `f32×3 pos`, `f32×3 rot`, `f32×3 linVel`, `f32×3 angVel` |
| ItemTransform | owner→H→all | unreliable-sequenced | `u32 itemNetId`, `u32 seq`, `f64 time`, `f32×3 pos`, `f32×3 rot (P,Y,R)`, `f32×3 vel` (20 Hz while simulating, like `PlayerTransform`) |
| ItemRest | owner→H→all | reliable | `u32 itemNetId`, `f32×3 pos`, `f32×3 rot` (sent at `HandleLanding`) |
| DisposeClaim | C→H | reliable | `u32 itemNetId`, `u32 binNetId` |
| TrashDisposed | H→all | reliable | `u32 itemNetId`, `u32 binNetId`, `f32 binCapacity`, `u8 byPlayerId` |
| ItemSpawned | H→all | reliable | `u32 netId`, `str classPath`, `f32×3 pos`, `f32×3 rot` (shared with `customers.md`) |

When a player disconnects, the host releases their locks (`LockChanged`) and drops their held item (`ItemReleased` with zero velocity).

## Open questions / next traces

- [x] **Trash into a bin.** Traced into `Container_BP_2`: `Item:UseItem` → `OnOnverlapedActor` → `UpdateTrashBinCapacity` → `UpdateThrowDistance` (see Flow G). The prologue item was not destroyed.
- [x] **Normal trash into a bin.** The trash bag flow (Flow H) is credited at release, the same as prologue trash. `TrashBin:EmptyTrash` spawns a `Trash_FinalProduct_C` bag.
- [ ] **When does a binned item disappear?** Neither trace saw a destroy: G kept the item, and H ended 0.7 s after the throw. Record 20+ s after a throw into the container (`TimedDestroyTrash` / `DestroySelfYolo` / `FlyToBag`).
- [x] **Is `UpdateTrashBinCapacity` double-counted?** Yes. One bag thrown into `Container_BP_2` called `UpdateTrashBinCapacity(TrashCapacity=100, IgnoreLimit=False)` twice in one frame (release `OnOnverlapedActor`, then the `Box` begin-overlap), and `CurrentCapacity` went 4218 to 4418. The bag had taken 50 out of `Trashcan_BP_18` (`EmptyTrash`, 50 to 0), so the amount comes from the thrown item, not from what was emptied. Co-op should sync the resulting capacity from the host, not replay the calls.
- [ ] Does a long arc throw that only reaches the bin in flight get credited (from `HandleLanding` or an overlap) instead of from `UseItem`?
- [ ] **Native handle change.** Where does the trash path set `HandleActor` (no `SetHandleActor` in the trace)? Does the `OnHandleActorUpdated` delegate fire on *every* path (shelf, box, tools)?
- [ ] **Plain drop vs throw.** Which input drops without throwing (`ReleaseHeldItem`? `ClearHandleActor`?), and what did the LMB `UseItem` at 2.867 s do?
- [ ] **Placing a product on a shelf** (`AShelf`): how the handle clears and how the product joins the shelf's state.
- [ ] **Opening a box** (`AItemBox.InventoryComponent`): whether contents spawn as actors, any RNG, and `HandleActorInventory` stacking.
- [ ] **Using the register** (`ACashShop:OnHandleItem`, `CashShop_BP`, `Cashing_Minigame`): the current-user lock and scanning a held product.
- [ ] **`GetCurrentUser` with no backing field.** How is it derived for the register and for employees (`GetCurrentEmployee`)?
- [ ] **Physics calls.** Are `SetItemPhysic`, `ActivatePhysicsOnObjectForFewSeconds` and `PhysicsHandleComponent` used on pickup or throw (all unseen, maybe native-only)?
- [ ] **Parameter values.** GSSTracer now logs them (`[Params]`, on by default for both). Record a trace for `UseItem(Throw, AimingTime)` and `OnHandleActorUpdated(Actor)`.
- [x] **Identity check.** Two instances loading the same save: all 3786 level-placed actor names match (`TrashItem37`, `Trashcan_BP2`, `FuelStation_Bp_2`, ...). The ~330 differences per side are all runtime spawns (`_2147...` suffix), which need the entity-id scheme.
- [ ] **Unobserved events.** When do `AGSSGameState.OnPlayerThrowed` and the dirt meter (`Dirty_Widget:OnDirtyLevelUpdated`) actually change state?

## Sources

- Trace: `research/traces/2026-12-01_trash-pickup-throw_fuel-pump.log` (summary: 216 unique functions; raw E=9703 S=264443 N=62124)
- Headers: `research/dumps/build-22000268/CXXHeaderDump/GSS2.hpp`: `AItem`, `AProduct`, `AGasStationProduct`, `AKeyItem`, `AItemBox`, `ATrashItemBase`, `ATrashBin`, `AInteractableActor`, `AInteractableBuilding`, `IInteraction`, `IInteractionInfo`, `UInteractionDefines`, `UGSS_InteractionManager`, `UGSS_PlayerOverlay`, `AGSSCharacterBase`, `AGSSPlayerCharacter`, `AGSSGameState`, `UInventoryComponent`, `FItemStruct`, `FSlotStruct`, `ACashShop`
- Headers (BP): `PlayerCharacter_BP.hpp`, `00_TrashItem.hpp`, `PickUpItem_Base.hpp`, `GSS_InteractionManager_WBP.hpp`, `GSS_PlayerOverlay_WBP.hpp`, `TrashBin_Base_BP.hpp`, `TrashBinSmall_BP.hpp`, `TrashBinSmall_In.hpp`
- Related: `docs/findings.md` (Dump index, Trace 1), `docs/systems/fuel.md`, `docs/systems/customers.md`, `docs/protocol.md`
