# Maintenance: dirt, trash, graffiti and repairs

> **Status:** syncing. Trash and dirt lying in the world ship (`game/maintenance`, message ids 150 to 153, action 40), trash in hands goes through item sync, bin fill and emptying are host-owned (messages 210 and 211, action 100), graffiti copies carry the host's look, wall paint is host-owned (messages 230 and 231), register wear and the sponge are host-owned (messages 212 and 213); untested with two players. The car wash is in `carwash.md`.
> **Sources:** dump build `research/dumps/build-22000268-full` (headers, bytecode, object dump); traces `2026-12-01_customer-visit-angry.log`, `close-station-sign.log`, `pc-order-and-delivery.log`, `register-checkout.log`, `register-checkout-params.log`, `probe-reads-shelf-trash-time.log`, `2026-12-12_car-wash.log`. Trash pickup, throws and bins are traced in `interaction.md` and not repeated here.
> **Needed by:** the maintenance sync cards (litter and dirt, cleaning, register durability, graffiti, garbage truck) on the Shop, Stock & Checkout and Station Building & Upgrades lists; the RNG audit (`rng.md`).

## Summary

Customers make the station dirty. They drop litter (`ATrashItemBase` actors) and leave dirt decals (`ADirtyDecal` actors such as footprints). The player and cleaning employees remove them with the hands, the trash bag, the broom or the vacuum gun. The HUD's broom and WC meters are **not stored values**: they are counts of live decal and trash actors in `AGSSGameState` arrays, compared with a per-level tolerance. Dirt makes customers angry (popularity reasons `TRASH`, `TOILET`, `DIRTY`).
Smaller loops sit beside it: the register wears with each scan and is cleaned with a sponge (`ACashShop.CurrentDurability`), a vandal NPC (Dennis) sprays graffiti decals on walls, wall paint loses durability, and the car wash pump clogs with trash.
In co-op every machine must see the same dirt actors, because the meters and customer anger are computed from them. So spawns and removals are host-decided entity events, and the meters follow without their own message.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AGSSGameState` | native | Registries of dirt (`HouseDecals`, `ToiletDecals`, `ShowerDecals`, `HouseTrashItems`, `ToiletTrashItems`, ...), delegate `OnDirtyLevelUpdated(HouseDirtyPercent, ToiletDirtyPercent, ShowerDirtyPercent)`, `GetDirtyStatus(out 3 percents)`, `GetTrashDropChance`, `GetRandomTrashItemClass`, `GetRandomToiletTrashItemClass` |
| `ACentralShop` | native | `DirtyClean: TArray<FCleanRange>` (`HouseDecalsTolerance`, `ToiletDecalsTolerance`, `ShowerDecalsTolerance`), `GetDirtyCleanStruct`. The meter's denominator (hypothesis: one entry per station level) |
| `AAICharacterBase` / `AIHumanBase_BP_C` | native / BP | Customer. `SpawnTrashByCustomer(DeltaTime)`, `SpawnDirtyActorByCustomer(DirtyDecalToSpawn)`, `UpdateCharacterDirtyStatus(DirtyCount)`, `CheckIsDirty`, `CalculateHappyAngry`; `CleanLevel: FCleanLevel{AlreadyChecked, TotalDecalsHit, DecalsToSpread, LimitAngry}` |
| `AInteractableDecal` | native | Base of dirt and painted decals: `DecalType` (`EDecalType`: `PaintedDecal`, `DirtyDecal`), `bBeingCleaned`, `SetBeingCleaned` |
| `ADirtyDecal` / `00_DirtyActor_C` | native / BP | A dirt decal: `OnOverlapBegin`, `IsBarStain`, `ArrayIndex`, `SpawnedOnWall`, `Wall_Colour` |
| `Dirty_Feet_C`, `DirtyActor_FootPrint_L_C` / `_R_C`, `DirtyActor_Dirt_C`, `DirtyActor_Poo_C`, `DirtyActor_SandSplash_C`, `DirtyActor_PaintColor_C` | BP | Dirt kinds. `Dirty_Feet_C` picks a random material in `ReceiveBeginPlay` |
| `ATrashItemBase` / `00_TrashItem_C` | native / BP | Litter (`bTrashFinalProduct`, `bBeingCleaned`, `TimedDestroyTrash`, `SetBeingCleaned`). BP: `OnAiCharacterOverlap`, `FlyToBag`, `ReceiveHit`. Subclasses `TrashItem_PrologueTrash_C` (27 `Trash_*` children), `Trash_FinalProduct_C` (full bag) |
| `ATrashBin` / `TrashBin_Base_BP_C` / `TrashBinSmall_BP_C` / `Container_BP_C` | native / BP | Bins. Covered in `interaction.md`. Small bin has a `DirtyTrigger` that calls `UpdateCharacterDirtyStatus`. Container broadcasts `GlobalEventSubsystem.OnTrashContainerTrashAmountChanged` |
| `ABigTrashBag` | native key item | Trash bag tool: `MaxTrashCapacity`, `MaxTrashBagCapacity`, `AddNewTrash(Product, out NewCapacity, out SpawnedTrash)`, delegate `OnTrashDestroyed(Success)` |
| `ABroom`, `UBroomWidget` | native | Broom tool (`ECircularMenuChoice::BROOM`). No UFunctions and no BP subclass in the dump (not loaded), so sweeping is native or in an unloaded BP (hypothesis) |
| `AVacuumGun`, `AVacuumProjectile` | native | Vacuum tool: `PullTrash`, `bDirtyActorCleaned`, `bTrashBinEmptied`. Unlocked by `Mail_Vacuum_C` (DLC001, hypothesis) |
| `Employee_Cleaning_C`, `EmployeeBroom_C` | BP | Cleaning employee task and its broom prop (workers doc). Uses `GSSFunctionLibrary:GetItemToClean`, `GetClosestDirtDecalToLocation`, `GetClosestTrashToLocation` |
| `GoToTrashBin_C`, `GoToGarbage_C` | BP tasks | A customer drops trash in a bin (`TrashBin:UpdateTrashBinCapacity`); the garbage truck empties the container (`TrashBin:EmptyTrash`) |
| `UPC_GarbageDeliveryTab` | native widget | PC tab: `TryOrderGarbageCollector`, `OrderGarbageCollector(Vehicle)` |
| `UTrashPenaltyDataAsset` | native | `DefaultPenaltyPerTrashSize`, `TrashPenaltyPerTrashType`, `TrashExceptions` (anger per trash size, hypothesis) |
| `Dirty_Widget_C` | BP widget | HUD meters: `GasStationSlider1` (broom), `ToiletSlider1` (WC), `WC_IMG`. `OnDirtyLevelUpdated_Event_0`, `UpdateDecal`, `CheckVisibility` |
| `ACashShop` / `CashShop_BP_C` | native / BP | Register wear and sponge: `EnableSponge(DeltaTime)`, `DurabilityUpdate(DirtyEffect, CurrentCashDurability, MaxCashDurability)`, `OnSpongeEnabled`, `BP_DurabilityDroppedBelowCriticVal`, `BP_DurabilityRoseOverCriticVal` |
| `AToilet` / `Toilet_BP_C`, `TakeToilet_C` (`UTakeTolietTask`) | native / BP | Toilet stall and the customer task that uses it |
| `Event_Denis_C`, `UDenisTask`, `DenisDecal_C`, `BikerDecals_C` | BP / native | Graffiti. The Dennis event spawns the vandal, `UDenisTask:FindWallToPaint` picks a wall, `DenisDecal_C` (an `ADirtyDecal`) is the tag. Eight `MI_Dennis_*` materials |
| `ACustomizationHousePart` / `CustomizationHousePart_BP_C` | native / BP | Walls: paint durability (`DynamicMaterials`), `OnTimeUpdated_Hours`, `AddCurrentDurability`, `RefreshPaintDurability`, `PaintingWall`; graffiti list `AddDecal(DennisDecal)`, `RemoveDestroyedDecals` |
| `ACarWash`, `ACarWashStation`, `ACarWashPistol`, `AWashableCarMesh` | native | The car wash: pump pressure, the trash that clogs the pump, the wash stations and the washing minigame. In `carwash.md` |
| `UClearSmallTrashObjective`, `UEmptyTrashContainerObjective`, `UThrowBigTrashObjective` | native | Quest objectives that count trash events |
| `BP_ClearTrashVolume_C` | BP | Trigger box that destroys overlapping trash after load |
| Enums (`GSS2_enums.hpp`) | | `ERenown_Reasons` (`TRASH`, `TOILET`, `DIRTY`), `EGSS_Stat` (`TRASH_PICKUP`, `DECAL_CLEANED_BROOM`, `TOILET`), `ECircularMenuChoice` (`BROOM`, `VACUUM_GUN`, `TRASH_BAG`, `PAINTBRUSH`, `RAG`, `PLUNGER`), `EDecalType`, `EInteractableTaskType` (`GO_TO_TRASH_BIN`, `TAKE_TOILET`) |

No generic "broken object" system exists in `GSS2.hpp`. Repairs in this game mean the register durability, wall paint durability, and the garage car-repair minigame (`AGSSGameState.RepairGameStrike` and friends, car services doc). `ASDToiletMinigame` (clogs, plunger) and `ARentalSpot` equipment durability belong to DLC maps (hypothesis).

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AGSSGameState.TotalDecals` (0x0770), `HouseDecals` (0x0780), `ToiletDecals` (0x0790), `ShowerDecals` (0x07A0) | actor arrays | Live dirt decals by area | decal spawn / destroy (native, hypothesis: in `ADirtyDecal` BeginPlay / EndPlay) |
| `AGSSGameState.TotalTrashItems` (0x07C0), `HouseTrashItems` (0x07D0), `ToiletTrashItems` (0x07E0), `TrashDirtToClean` (0x07F0) | actor arrays | Live litter by area; the employee work list | spawn, pickup, landing, destroy |
| `AGSSGameState.OnDirtyLevelUpdated` (0x07B0) | delegate | Fires with the three percents after any registry change | see Flow |
| `ACentralShop.DirtyClean` (0x0410) | `TArray<FCleanRange>` | Tolerances: how many decals make 100 percent (hypothesis) | data |
| `AGSSGameState.TrashDropChance` (0x0BA8), `ValidCustomerTrashClass` (0x0BB0), `ValidCustomerToiletTrashClass` (0x0BC0) | float, class arrays | Litter chance and pool | config / progression |
| `AAICharacterBase.CleanLevel` (0x0718) | `FCleanLevel` | Per customer: decals stepped on, decals still to spread, anger limit | `DirtyDecal:OnOverlapBegin` (hypothesis) |
| `AAICharacterBase.TrashTimeCheck` (0x07B0), `TrashTimeToSpawn` (0x07B4), `TrashPreventTimeToSpawn` (0x07B8) | float | Litter timer per customer | `SpawnTrashByCustomer` each tick |
| `AInteractableDecal.bBeingCleaned` (0x0249), `ATrashItemBase.bBeingCleaned` (0x03B8) | bool | Claimed by a cleaning employee | `SetBeingCleaned` |
| `ATrashBin.CurrentCapacity` (0x0578), `bIsFullTrashBin` (0x0584) | float, bool | Bin fill (`interaction.md`) | throws, `EmptyTrash` |
| `AGSSGameState.TrashBagCapacity` (0x0A60), `ABigTrashBag.MaxTrashCapacity` (0x0348) | float | Trash bag fill | `AddNewTrash` |
| `ACashShop.CurrentDurability` (0x079C), `MaxDurability` (0x07A0), `bDurabilityIsUnderCriticLevel` (0x0708) | float, bool | Register cleanliness | each scan (down), sponge (up) |
| `ACashShop.BlockCashWhenReachThisDurability` (0x0728), `DurabilityLossMultiplier` (0x0620), `CleanSpeedMultiplier` (0x0624), `SpongeTime` (0x0774), `CurSpongeTime` (0x0778) | float | Register wear tuning; the block threshold | data, sponge timer |
| `ACustomizationHousePart.DynamicMaterials` (0x0230) | `TArray<FWallMaterialStruct>` (0x28 each) | Per wall side: `DynamicMaterial` (MID, 0x0), `CurrentDurability` (0x8), `MaxDurability` (0xC), `WallSide` (0x10, `EWallSide` Front/Back), `CurrentColour` (0x14, `FLinearColor`), `ColorType` (0x24, `EColorType` BASIC/METALIC/WALLPAPER) | `OnTimeUpdated_Hours` (wear, hypothesis), painting (`CameraSnapPoint_C`) |
| `ACustomizationHousePart.MaterialWallpaper` (0x0270), `Material0`, `Material1` | `FSoftObjectPath` | Wallpaper material, and (hypothesis) the paint and metallic base materials | `ChangePaintType` (hypothesis) |
| save `UGSSSaveGame` `FSavedWallInfo` (`SavedWalls`) | struct array | Per wall: `MaterialStructFront` / `MaterialStructBack` (`FSavedWallMaterialStruct`: durability, side, colour, type), `OriginalPathName`, `PathName`, `MaterialWallpaperPath`, `bWallTypeEdited` | save |
| `ACustomizationHousePart.InteractableDecals` (0x02A0) | decal array | Graffiti on this wall | `AddDecal`, `RemoveDestroyedDecals` |
| `AGSSGameState.bDennisCanActivate` (0x093B) | bool | Gate for the Dennis event | progression |
| save `UGSSSaveGame.TrashItems` (0x03D0), `SavedTrashBin` (0x0630), `SavedDecals` (0x0400), `SavedCashShop` (0x0640) | arrays | Trash (path, class, transform), bin capacity, decals, register mesh and colour | save |

`FSavedCashShop` holds only `MeshIndex` and `Color`, so the register durability is either not saved or saved elsewhere (hypothesis). Whether `SavedDecals` holds dirt decals or only painted DLC decals is open.

## Flow

### Customer litter (seen, caller muted)

`pc-order-and-delivery.log` 120.123: `00_TrashItem_C:UserConstructionScript` then `TrashItem_PrologueTrash_C:ReceiveBeginPlay` / `00_TrashItem_C:ReceiveBeginPlay` on a new `Trash_Paper_03_C`, then `Dirty_Widget_C:OnDirtyLevelUpdated_Event_0` and `UpdateDecal`, then the item's `SphereOverlap` fires `00_TrashItem_C:OnAiCharacterOverlap`. The parent is muted (indented under a per-frame call). From bytecode the only BP caller of `AICharacterBase:SpawnTrashByCustomer` is `AIHumanBase_BP_C:ExecuteUbergraph_AIHumanBase_BP`, which `AIHumanBase_BP_C:ReceiveTick` enters. So litter is a per-customer timer roll on tick (hypothesis: `TrashTimeCheck` and `TrashDropChance`, class from `GetRandomTrashItemClass`).

### Customer dirt (seen, caller muted)

`customer-visit-angry.log` 76.769 and 77.053, `close-station-sign.log` 8.983: `Dirty_Feet_C:ReceiveBeginPlay` with a muted parent, then `Dirty_Widget_C:OnDirtyLevelUpdated_Event_0` and `UpdateDecal` in the same frame. The BP caller is again the `AIHumanBase_BP_C` ubergraph (`AICharacterBase:SpawnDirtyActorByCustomer`), which also reads `CleanLevel.TotalDecalsHit` and calls `RandomIntegerInRange` / `RandomFloatInRange`. Reading: a customer who stepped in dirt spreads footprints (`DecalsToSpread`) as they walk (hypothesis).

### The meters

1. A dirt actor joins or leaves a registry (spawn, pickup, landing; `interaction.md` saw the event on trash pickup and on each `00_TrashItem_C:ReceiveHit`).
2. Native code broadcasts `AGSSGameState.OnDirtyLevelUpdated` (no UFunction call is visible; only the BP listener shows).
3. `Dirty_Widget_C:OnDirtyLevelUpdated_Event_0` (S) then `UpdateDecal` sets `GasStationSlider1` (house) and `ToiletSlider1`. The shower percent is ignored by this widget.

`00_TrashItem_C`'s ubergraph touches `GSSGameState.HouseTrashItems` / `ToiletTrashItems` / `HouseDecals` / `ToiletDecals`, so the item itself picks its area (hypothesis: by where it lands).

### Customer reaction (static)

`00_TrashItem_C:OnAiCharacterOverlap` and the small bin's `DirtyTrigger` call `AICharacterBase:UpdateCharacterDirtyStatus`. The trash ubergraph also has a `GoToHome` call, so a customer can leave over trash (hypothesis). Popularity loss uses `ERenown_Reasons::TRASH` / `DIRTY` / `TOILET` through `GSSGameState:UpdateHappyAngry` (see `money.md`). Customer overlaps with litter are in `close-station-sign.log` 4.983 and 5.167.

### Cleaning (static except trash)

- **Hands, throws, bins, bag:** `interaction.md` flows A to H. `TrashBin_Base_BP_C`'s ubergraph reads `TrashBin.SingleTrashMax` and calls `K2_DestroyActor` (hypothesis: small items are destroyed on entry).
- **Broom:** tool wheel `PlayerCharacter_BP_C:SpawnTool(BROOM)`, then `GSSPlayerCharacter:SpawnPlayerItem`, like the bag. The sweep is not visible in bytecode. It ends in the decal's destruction (`00_DirtyActor_C:ReceiveDestroyed`) and `EGSS_Stat::DECAL_CLEANED_BROOM` (hypothesis).
- **Employee:** `Employee_Cleaning_C` asks `GSSFunctionLibrary:GetItemToClean`, claims the target with `InteractableDecal:SetBeingCleaned` / `TrashItemBase:SetBeingCleaned`, plays a montage, then calls `K2_DestroyActor` or `TrashBin:EmptyTrash` and `StatKeeper:AddValue`.
- **Garbage truck:** `PC_GarbageDeliveryTab:TryOrderGarbageCollector` (no payment; see the garbage truck order below), then the truck NPC runs `GoToGarbage_C`, which calls `TrashBin:EmptyTrash` on the container.

### Register wear and sponge (traced)

- `register-checkout-params.log` 4.865 to 15.149: one `CashShop_BP_C:DurabilityUpdate` per scanned product (8 in one checkout), each inside `CashShop:SetHoldingItem` (N). Wear is per scan.
- `register-checkout.log` 17.951: RMB in the register runs `CashShop:CameraControl` (N), then `CashShop_BP_C:OnSpongeEnabled`. From 18.084 `DurabilityUpdate` fires every frame (muted at 18.668) while the sponge scrubs (native `EnableSponge(DeltaTime)`, hypothesis). At 18.902 RMB release: `CameraControl`, `OnSpongeEnabled`.
- `CashShop_BP_C`'s ubergraph reads `BlockCashWhenReachThisDurability` (hypothesis: below it the register refuses to scan until cleaned).

### Toilet (static)

A customer whose task list has `TakeToilet_C` (chance `UAIManager.ToiletPercent`, `customers.md`) walks to a `Toilet_BP_C` stall (`IteractableActorTask:FindAndAddAsCustomer`), plays the action, and adds `EGSS_Stat::TOILET`. Toilet dirt is the `ToiletDecals` / `ToiletTrashItems` registries, filled from `ValidCustomerToiletTrashClass` and decals like `DirtyActor_Poo_C` (hypothesis).

### Graffiti (static)

`Event_Denis_C` listens to `GSSGameState.OnGameTimeUpdated` (`CalcTime`), checks `bDennisCanActivate` or `GlobalEventSubsystem.ForceSpawnDenis`, rolls `RandomIntegerInRange`, and `SpawnDenis` spawns the NPC with `AIBlueprintHelperLibrary:SpawnAIFromClass` and a `DenisPaintingWallTask`. `UDenisTask:FindWallToPaint` picks a wall. `DenisDecal_C:ReceiveBeginPlay` picks a material (random, streamer-safe variant) and the wall records it (`CustomizationHousePart_BP_C:AddDecal`). Removal: painting over fires `GlobalEventSubsystem.OnDenisDecalPaintedOver(ParentWall)`; whether the broom also works is open.

### Wall paint (static)

- **Tool:** `PaintBrush_BP_C` (`APaintBrush`: `CurrentLinearColor`, `PaitingColor` as `FPaintingColor` with `ColorName`, `CurrentLinearColor`, `ColorType`, `MaterialInstance` soft pointer), the roller with `PaintRollerAnimBp_C`. Its own bytecode only makes the `WBP_PaintBrush_C` widget.
- **Minigame:** clicking a paintable wall with the roller (`CustomizationHousePart_BP_C` ubergraph reads `PaintBrush.CurrentLinearColor`, `bIsPartPaintable`, `GetDurabilityByColor`, spawns a `CameraSnapPoint_C` deferred and blends the view to it). `CameraSnapPoint_C` holds `TargetCustomizationPart`, `Direction` (the side), `NewColor`, `PaintColorType`; `SpawnPoints` places `PaintWallControlPoint_C` actors from `GetAllSpawnPointsLocation(side)`, and `WBP_WallPaint_C` runs the rhythm bar (and `TrySpawnDirtyPaintDecal`, the splats the litter sync already shares).
- **Applying:** the `CameraSnapPoint_C` ubergraph calls `CustomizationHousePart:ChangePaintType(FPaintingColor, Side)`, `SetWallColour(Side, Current, Max, Colour, Type)`, `PaintingWall(...)` and `SetWallEndColor(Side, Colour, Type)`, and lerps the side's `DynamicMaterial` with `SetVectorParameterValue` / `SetScalarParameterValue`; `OnPaintingFInish` then `CalcDurability` from the control points hit. It also destroys the wall's graffiti and fires `OnDenisDecalPaintedOver`. Order and arguments need a trace.
- **Per side, per wall actor:** every call takes an `EWallSide`; state is one `FWallMaterialStruct` per side.
- **Loading:** `CustomizationHousePart_BP_C:SetupColors` reads each side and calls `LoadWallColor(Side, Current, Max, Colour, Type, WallpaperInstance)`; edited walls are respawned by `GSSGameInstance:SpawnEditedWall` from `FSavedWallInfo`.
- **Identity:** walls are level actors with stable paths, e.g. `/Game/Maps/Sublevels/GasStation_Levels/GasStation_lvl1_Addon.GasStation_lvl1_Addon:PersistentLevel.GasStation_door33_5` (48 `Customization_*_BP_C` in the object dump: walls, windows, pillars). A wall changed with the hammer is spawned at run time and keeps its level path in `OriginalPathName`.

### Car wash

In `carwash.md`: the pump and its trash, the wash cycle, the 2026-12-12 trace, and every pass of the car wash and pistol sync ("Implemented: car wash" and the sections after it).

### Garage repair

In `garage.md`, including the lift's screens and the HUD (there is no repair timer in this build; the HUD's timer overlay is collapsed and never written) and, since 2026-12-12, the screens and the end of a job on clients (`LiftScreens`). The stats of a finished job go to the players who fixed its parts (`stats.md`, "Implemented: garage jobs"). The Host tools row "Garage customer on a lift" and how a repair car reaches its lift are in `garage.md` ("Host tools: a garage customer straight on a lift").

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `AICharacterBase:SpawnTrashByCustomer` | n/a | Native called from `AIHumanBase_BP_C`'s ubergraph, so it can't be blocked. Replicas drop nothing (`rng.md`). **Host:** the new item is caught by the scan |
| `AICharacterBase:SpawnDirtyActorByCustomer` | n/a | Same as above. **Host:** the decal is caught by the scan and sent as `LitterSpawn` |
| `ADirtyDecal` / `ATrashItemBase` BeginPlay (`NotifyOnNewObject` on the classes) | post | **Host:** the general spawn watcher for every source (customers, `EmptyTrash`, car wash, Dennis). Assign a net id |
| `00_DirtyActor_C:ReceiveDestroyed`, `00_TrashItem_C:ReceiveDestroyed` | post | **Host:** send `DirtRemoved` / `TrashRemoved`. **Client:** a local destroy not applied by the mod is a desync; log it |
| `AICharacterBase:UpdateCharacterDirtyStatus`, `AICharacterBase:CheckIsDirty` | pre | **Client:** can't be blocked (natives, ADR 0002). Block their Blueprint overlap callers on replicas instead; see `satisfaction.md`, gap 4 |
| `Dirty_Widget_C:OnDirtyLevelUpdated_Event_0` | post | Debug only: compare the percents on both sides after a sync |
| `GSSGameState:GetDirtyStatus` | call | Read the three percents for logs and tests |
| `InteractableDecal:SetBeingCleaned`, `TrashItemBase:SetBeingCleaned` | post | **Host:** a claim. Use it as the lock for employee targets, so a player can't sweep what an employee is cleaning |
| `TrashBin:EmptyTrash` | n/a | Native called from `TrashBinSmall_BP_C:SimpleInteraction`, `Employee_Cleaning_C` and `GoToGarbage_C`, so it can't be blocked; the bag is spawned by `SimpleInteraction` itself, after it (trace J.5). **Used** by the host for a client's action 100, and to apply a lower `BinState` |
| `TrashBinSmall_BP_C:SimpleInteraction` | block (client) | **Used:** a client with the bag asks the host (action 100), then runs the click itself |
| `TrashBin:UpdateTrashBinCapacity` | post (client) | **Used:** inside the local player's `Item:UseItem`, sent as `BinFill` |
| `TrashBin_Base_BP_C:OnOnverlapedActor`, its `Box` begin-overlap | block | **Used:** skipped outside the local player's `Item:UseItem` |
| `CashShop_BP_C:DurabilityUpdate` | post / call | **Used:** watched only to log the `DirtyEffect` the game passes; called with the host's value to redraw (see "Implemented: register wear"). Wear and sponge are polled |
| `Event_Denis_C:SpawnDenis`, `UDenisTask:FindWallToPaint` | pre | **Client:** block (host event) |
| `CustomizationHousePart:OnTimeUpdated_Hours` | n/a | Not blocked: wear runs on every machine on the shared clock, and the host's durability wins when it drifts by 0.5 |
| `CustomizationHousePart:LoadWallColor` | call | **Used:** applies another player's paint to one side, as a save load does |
| `PC_GarbageDeliveryTab:TryOrderGarbageCollector` | block, post | **Used.** Client: the PC button's call is skipped and sent as action 190; the gamepad's call (from Blueprint) runs and is sent too. While the client's PC shows the host's truck, both run and the game refuses them itself, and nothing is sent |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Litter spawn (timer, chance, class, place) | host | Suppress `SpawnTrashByCustomer`; spawn from `ItemSpawned` |
| Dirt decal spawn (footprints, spread, toilet dirt) | host | Suppress; spawn from `DirtSpawned` |
| Meters (house, WC, shower) | derived from the synced actors | Nothing extra; recompute locally. Send `DirtLevel` only if the counts drift |
| Customer reaction to dirt (anger, leaving) | host | Suppressed with the customer AI (`customers.md`) |
| Sweeping a decal, picking or bagging trash | the cleaning player's machine claims, host confirms | Send `CleanRequest`; hide the decal locally at once; host replies with `DirtRemoved` or rejects |
| Employee cleaning | host (employees are host AI) | Show replicas only |
| Bin capacity, emptying, garbage truck | host | **Done:** `BinState`, `BinFill`, action 100, action 190 (truck order) |
| Register durability | host; the player using the register wears or cleans it in its own game | **Done:** `RegisterWorn` deltas to the host, `RegisterWear` to everyone |
| Graffiti (Dennis event, wall, material) | host | **Done:** the event is blocked on clients (`events.md`); the decal comes as `LitterSpawn` with its look and wall |
| Wall paint wear and repaint | host | **Done:** `WallPaint`; a client's repaint runs locally and is reported (`WallPainted`) |

## Sync design (draft)

Trash items reuse `interaction.md`: `ItemSpawned`, `ItemTransform`, `DisposeClaim`, `TrashDisposed`. New messages:

| Message | Dir | Channel | Fields |
|---|---|---|---|
| DirtSpawned | H to all | reliable | `u32 netId`, `str classPath`, `f32x3 pos`, `f32x3 rot`, `f32x3 decalSize`, `u8 materialIndex` (the random pick), `u8 area` (house / toilet / shower / wall), `str wallPath` (empty unless graffiti) |
| DirtRemoved | H to all | reliable | `u32 netId`, `u8 cause` (broom / employee / vacuum / paint / other), `u8 byPlayerId` (0xFF = NPC) |
| TrashRemoved | H to all | reliable | `u32 netId`, `u8 cause` (bag / bin / employee / vacuum / volume), `u8 byPlayerId` |
| CleanRequest | C to H | reliable | `u8 seq`, `u32 targetNetId`, `u8 tool` (`ECircularMenuChoice`) |
| CleanResult | H to C | reliable | `u8 seq`, `u8 result` (ok / claimed / gone) |
| BinState | H to all | reliable | `u32 binNetId`, `f32 capacity`, `u8 full` |
| RegisterDurability | owner to H to all | reliable, on change, at most 5 Hz | `u32 registerNetId`, `f32 current`, `f32 max` |
| WallPaint | H to all | reliable, on change | `str wallPath`, `u8 side`, `f32 current`, `f32 max`, `f32x4 colour`, `u8 colorType` |
| CarWashState | H to all | reliable, on change, at most 2 Hz | `f32 pressure`, `f32 maxPressure`, `f32 sinceLastSpawn` |
| DirtLevel | H to all | reliable, on join and on mismatch | `f32 house`, `f32 toilet`, `f32 shower` (check only) |

Join-in-progress: the joiner loads the host save, so saved trash, bins and decals start equal. The host then sends every live decal and trash item that is newer than the save, all `BinState`, `RegisterDurability` and `CarWashState`.

The draft above was cut down for the first version below: one spawn and one gone message cover trash and decals alike, cleaning is a player action instead of a `CleanRequest` / `CleanResult` pair, and trash items reuse item sync only for hands.

### Implemented: trash and dirt (`game/maintenance`, `core/sync/LitterSync`)

`LitterSpawn` (150), `LitterGone` (151), `LitterAnnounce` (152), `LitterSynced` (153) and action 40 (`k_action_litter_clean`). Runs with `[Sharing] ShareCustomers`, since a client that shows the host's customers has no customers of its own to drop anything.

- **What counts:** every live, shown actor of `ATrashItemBase` (litter, full bags `Trash_FinalProduct_C`, car wash trash, empty bottles) and `ADirtyDecal` (footprints, stains, puddles, graffiti `DenisDecal_C`). Each machine finds them with `FindAllOf` once a second (`LitterActors::scan`), and four times a second while a piece is waiting for its name (a host piece not yet lying still, a client's own piece not yet announced). A client also scans on the tick after a `LitterSpawn` arrives. A named piece is read once and then only looked for: the scan keeps its class per handle and returns the unnamed pieces. `ADecalToPaint` (painted DLC decals) is left out.
- **Host:** names every piece it finds with an id from the entity id space and broadcasts `LitterSpawn` (class, pose, scale). A named piece missing from a scan (picked up into a bag, swept, destroyed by an employee, a bin, the garbage truck) goes out as `LitterGone`. Joiners get a `LitterSpawn` per piece at its pose now, then `LitterSynced`.
- **Client:** pairs each host piece with an unnamed actor of its own of the same class within 50 cm (the save both loaded), else spawns one from the class (`ReplicaSpawner`) at the host's pose and scale. After `LitterSynced`, anything of its own the host did not name is destroyed: the host cleaned it after its last save.
- **Cleaning on a client:** a named piece that disappears from the client's scan is reported with action 40; the host destroys its own copy and broadcasts `LitterGone`. The client forgets the piece at once, so a denied clean (the host already lost it) needs nothing more.
- **Trash a client makes itself** (a full bag out of a bin or the bag tool, an empty bottle, car wash trash): a loose, unnamed piece that has waited 2 s for a host name is sent as `LitterAnnounce` with a token. The host pairs it with an unnamed copy of its own within 1 m (item sync may have made one) or spawns it, then broadcasts `LitterSpawn` with the token, and the client binds its own actor by the token. A piece in the client's hand is left to item sync and named once the host's copy appears.
- **Client spawn rolls:** customer and car replicas call `SpawnTrashByCustomer` and `SpawnDirtyActorByCustomer` every frame but dropped nothing in a 300 s client trace (`rng.md`), and both are natives called from `AIHumanBase_BP_C`'s ubergraph, so they can't be blocked (ADR 0002). No `k_rules` entry was added. If replica litter ever shows up, it would be announced like a player's; the fix then is to block `AIHumanBase_BP_C:ReceiveTick` on replicas.
- **In hands:** `ItemActors::is_shared` now takes `ATrashItemBase` as well as shop products, so trash and full bags a player picks up, carries, drops or throws show for everyone through `ItemSpawn` to `ItemGone`. The copy item sync uses is the litter copy lying at the same spot (`find_loose`, 25 cm).
- **Pieces item sync moves are skipped.** An unnamed piece in a hand or in the air (`ItemShare::moving`: this machine moves it, or its copy follows another player's stream) is left out of the scan on every machine. Before, a copy item sync had spawned (no lying copy within 25 cm) was a stranger to the litter scan: the host named it at once, and a client announced it 2 s later, wherever it was at that moment, and the other machine spawned a static litter copy there with no physics. In the 2026-12-11 23:30 test every client pickup the host had no copy for was followed within about a second by `host pieces: 0 matched to this game's own, 1 spawned` on the client (39:31.664 item 642 then 39:32.516, 55.321 656 then 56.516, 40:04.179 661 then 04.515, 40.267 677 then 41.515, 44.841 679 then 45.518, 48.137 685 then 48.514, 52.026 688 then 52.523): a bag left hanging at the client's own hand. The client's replica of host item 652, spawned at 39:51.170, was announced as new litter at 39:53.518 (`this game made a Trash_FinalProduct_C at (4254, 12536, -760)`), and host items 652 and 669 were picked up at exactly the mid-air spots (`(3389, 12418, -636)`, `(3462, 12524, -622)`) the client had announced as litter 646 and 658.
- **New pieces are named once still.** A stranger is named (host) or announced (client, after its 2 s wait) only when it lies within 5 cm of where the previous scan saw it (`LitterSync::settled`), so a bag still falling out of a bin is named where it lands, not in the air. With the faster scan the two sightings are 0.25 s apart. Only the first pose is ever sent, so a piece named mid-fall used to hang there on the other machines.
- **Meters:** nothing extra. The broom and WC meters count the decal and trash actors, which now match.

Hypotheses for the first two-player test:
- A trash item or decal spawned from its class at a pose looks and behaves like a dropped one (decal size comes from the class; the random footprint material may differ, which is cosmetic).
- Cleaning destroys the actor or hides it within a second; a cleaned piece that lingered hidden longer would still be reported, once it is hidden.
- The client's own cleaning employees (workers run on every machine, `rng.md`) also clean the host's trash through action 40. That is accepted until worker sync.
- A piece of trash item sync has seen and that is then bagged on a client may flash back for up to a second: item sync spawns a destroyed copy again once (`check_copies`) until the host's `ItemGone` arrives.

Graffiti (`DenisDecal_C`, `BikerDecals_C`) rides the same messages: `LitterSpawn` carries the decal's look as an optional entry (below, "Implemented: graffiti look").

Not covered: the car wash pump (register wear and wall paint have their own sections below).

### Implemented: trash bins (`game/maintenance/BinShare`, `TrashBins`, `core/sync/BinSync`)

`BinState` (210, host to all), `BinFill` (211, client to host) and action 100 (`k_action_bin_empty`). Bins are the `TrashBin` actors `EntityRegistry` already names. Runs with `[Sharing] ShareCustomers`, like the litter.

- **Host owns the fill.** It reads `ATrashBin.CurrentCapacity` and `bIsFullTrashBin` of every named bin 4 times a second and broadcasts `BinState` on change; joiners get one per bin. Everything that fills or empties a bin on the host (its player, customers' `GoToTrashBin_C`, employees, the garbage truck) shows up in that read.
- **Throws on a client.** A bin counts trash inside the thrower's `Item:UseItem` (flows G, H and J in `interaction.md`: `TrashBin_Base_BP_C:OnOnverlapedActor` and the `Box` begin-overlap, each calling `TrashBin:UpdateTrashBinCapacity`). The client watches `UpdateTrashBinCapacity` (post) while its own player's `UseItem` runs and sends each call as `BinFill` (amount, `IgnoreLimit`); the host makes the same call on its bin. Both calls of the double count are sent, so the host ends where the thrower's game did. The doubled `[bins] this player put 100 into bin N; telling the host` lines (2026-12-11 23:39:34.445 and .446, every first throw of an item) are these two game calls, not two hooks: `BinShare::install` registers a block and a post hook on each of the two functions, which is why the start of the log lists each twice. A re-throw of an item already lying in the box logs once (41:27.220), since the box sees no new overlap. The host's bin went up 200 for each of its own bag throws too (`bin 116 set to the host's 925 (was 725 here...)`, the host throwing item 652), and `percent 1.7` at 1725 is the native's fill percent (every apply line has capacity / 1000, so the container holds 100000), not over full. The host applies each `BinFill` once, with the client's `IgnoreLimit`, so the native still turns down a fill past `MaxCapacity`.
- **Overlaps outside a throw are skipped on every machine**, except for an item this player let go of in the last 5 s (its `Item:UseItem` recorded the item): a throw from further away reaches the bin's `Box` after `UseItem` returned, and in single player that landing counts and destroys a small item. In the 2026-12-04 03:35 test the host's banana thrown at 03:36:17.009 overlapped the bin at 17.143, was skipped, stayed lying there and had to be picked up and dropped in again. `UpdateTrashBinCapacity` during such a landing is reported like one inside `UseItem`. `TrashBin_Base_BP_C:OnOnverlapedActor` and its `Box` begin-overlap event are still blocked for anything else (copies another player threw, which item sync turns collision back on for when they come to rest, and litter copies), since the thrower's game has already counted them.
- **A client's own bins** are put back to the host's level when they have differed from it for 2 s (counted from the last `BinState` or the client's own report). That covers the client's own employees and garbage truck, which still run there.
- **Emptying into a bag.** The client blocks `TrashBinSmall_BP_C:SimpleInteraction` when its player is emptying with the bag (inside `BigTrashBag_BP_C:InpActEvt_LPM_K2Node_InputActionEvent_0`, which calls the click straight from Blueprint, or `HandleActor` is an `ABigTrashBag`) and the bin has trash, and asks with action 100. The Blueprint finds the player with `GetGSSPlayerCharacter`, so `Pawn` may be empty and the local player stands in. If the click still gets through (2026-12-04 test: the joiner emptied bin 120 with no ask, then put it back to 100), a post hook on `TrashBin:EmptyTrash` sees the player's own emptying and sends action 100 afterwards instead of putting the bin back; the bag already made here is shared as litter. The host refuses a bin that is already empty, otherwise calls `TrashBin:EmptyTrash` on its own bin and answers with the level it had. The client then runs the click itself (writing the old level back first if the host's empty level already arrived), so its game spawns the `Trash_FinalProduct_C` bag and empties its bin as in flow H. The bag is made once, on that client, and reaches everyone as a `LitterAnnounce` (the same path as any trash a client makes). A refused click shows the toast "This bin was already emptied".
- **The vacuum gun.** Its shot empties small bins straight from Blueprint (`BP_VacuumProjectileBase_C:CleanTrashBin` calls `EmptyTrash`). A client counts that call as its own emptying and asks with action 100 the same way (`tools.md`).
- **The host's own click** is not gated: it empties its bin and spawns the bag locally, the next read sends the empty level, and a client asking for the same bin afterwards is refused.
- **Naming bins:** bins get their ids from `EntityRegistry`, which rescans every 2 s (bins in sublevels that stream in later are named then). `EntityRegistry` skips actors being placed, but only shelves and decorations: every placeable actor inherits `bIsGhost` / `bConstructionMode`, and after that skip was added the host named 0 bins in the 2026-12-04 03:07 test (`sent player 2 the fill of 0 trash bins`). `BinShare` logs `N trash bins have ids` whenever the count changes, and warns once if the world has bins and none has an id 6 s after they were first seen.
- **What draws the fill:** the small bin's `SM_Trashbin_open` mesh component, switched with `SetStaticMesh` among `SM_Trashbin_open` and `SM_Trashbin_lvl1` to `lvl4` (object dump) in `TrashBinSmall_BP_C:OnTrashBinCapacityUpdated(TrashCapacity, TrashBinCapacityInPercent)`, which compares the percent (`LessEqual_FloatFloat`, `NotEqual_FloatFloat`) *(hypothesis: the thresholds; no full bytecode)*. `TrashBinSmall_In_C` inherits it. The container shows the bags lying in it, which are litter actors. A client logs each apply as `bin N set to the host's X (...); percent P, redrawn by the game|by the mod|no, fill mesh A to B`.
- **Applying the host's level** goes through the bin's own calls so it redraws. The Blueprints redraw in `OnTrashBinCapacityUpdated` (the small bin's fill mesh, flies and sound; the container's event lists or destroys the bags inside), which the native calls fire with the level they end on. To an empty level: `EmptyTrash`. To any other level: the full flag is written, `CurrentCapacity` is set to the current level if it is below the target and to 0 otherwise, and `UpdateTrashBinCapacity(rest)` lands exactly on the host's level, with `IgnoreLimit` off as in a throw unless the level is past `MaxCapacity` or the rest is more than `SingleTrashMax`. The native returns false and neither fills nor redraws when it turns a change down (2026-12-04: 50 from 0 on a small bin went through with percent 20, 100 from 0 and 8334 on the container did not), so a refusal is tried again with `IgnoreLimit` on. If a post hook on `OnTrashBinCapacityUpdated` saw no redraw during that, the mod calls the event itself with the native's out percent, or `capacity / MaxCapacity * 100` (the native's scale) when there is none. Then the exact values are written again. `EmptyTrash` is never used for a partial drop: on the container it destroys every bag lying inside, which litter sync owns. That was what happened in the 2026-12-04 test, where the joiner's container (12450 after the load-time recount, host 11421) was emptied and its 11 bags were reported as cleaned and removed on both machines.

Hypotheses for the first two-player test:
- Bins count trash only inside `Item:UseItem` (seen in G, H.5 and J.7; no later landing was ever credited). If a throw that lands later is counted in single player, the overlap block loses it on every machine.
- A copy coming to rest inside a bin would otherwise be counted on that machine (not seen in a trace; the load-time recount of bags in the container at 6.814 in `continue-from-menu.log` shows that overlaps outside a throw do count).
- Running `TrashBinSmall_BP_C:SimpleInteraction` a round trip after the press still works: the player holds the bag tool until it is put away (H.3, 0.7 s later).
- `UpdateTrashBinCapacity` with `IgnoreLimit=True` and `EmptyTrash` redraw a small bin and the container the same way a throw does.

### Implemented: the garbage truck order (`game/maintenance/GarbageOrders`, `core/sync/GarbageOrder`)

Tutorial quest 20 waits for `GlobalEventSubsystem.OnTrashTruckOrdered`. Before this, a client's order queued a truck only in its own game, where no special vehicle spawns, and the host's quest never heard of it.

What the game's order does (disassembly of the natives, `PC_GarbageDelivery_WBP_C` bytecode): `TryOrderGarbageCollector` looks up the widget's `VehicleRowName` (`Garbage`) in the vehicles table, loads the row's truck class (`TrashTruck_BP_C`) and calls `OrderGarbageCollector`. That refuses with "Ordering is impossible - Delivery on the way" when a manager's check says so, grants the `GSS_ACH_17_ORDER_TRASH_COLLECTION` achievement, appends the class to `AIManager.ComingVehicles`, broadcasts `OnTrashTruckOrdered` and updates the PC widget. Nothing is paid.

Action 190 (`k_action_order_garbage`, no args), under `[Sharing] ShareCustomers`:
- **Client:** the PC button calls the native through ProcessEvent, so a block hook skips it and asks the host. One request is out at a time (15 s). The gamepad path (`OnKeyDown` in the widget's Blueprint) can't be blocked: a post hook asks the host as well and, for 30 s, takes this game's own `TrashTruck_BP_C` back out of its `ComingVehicles`. An accepted order shows "The garbage truck is on its way"; a refusal shows "The garbage truck is already on its way" or "The host couldn't order the garbage truck".
- **Host:** refuses when a `TrashTruck_BP_C` already waits in `ComingVehicles` or one is out on the map (Denied, one byte: the reason). Otherwise it appends the truck class to its `ComingVehicles` and fires `OnTrashTruckOrdered` to every bound listener, the same order the game uses. Its spawn tick sends the truck, whose driver empties the container; the bins and the bags reach clients through bin and litter sync. The host's own orders just run.
- **Achievement:** when the host accepts a client's clicked order, the client grants itself `GSS_ACH_17_ORDER_TRASH_COLLECTION` on its own achievement manager (`quests.md`, "Implemented: achievements for purchases"). A gamepad order already ran in the client's game, which granted it there, so nothing more is done for it. The host's own orders get it from the game. Not done: the manager's own refusal check, approximated by the two checks above.

Hypotheses:
- The PC button is bound natively in `NativeConstruct` and reaches `TryOrderGarbageCollector` through ProcessEvent. If not, the click runs on the client too and is handled like the gamepad path.
- The host's truck shows on clients as one of the host's vehicles, like the products truck.
- The quest's objective listens to `OnTrashTruckOrdered` through a dynamic binding, which `Broadcast` calls.

Trace: client orders the truck in quest 20. Client log `[garbage] asked the host to order the garbage truck`, then `the host ordered the garbage truck`; host log `player 2 ordered the garbage truck: queued here (ComingVehicles: TrashTruck_BP_C); OnTrashTruckOrdered told N listener(s)` with N at least 1 while the quest is active. The truck drives in on both screens and quest 20 completes on the host.

#### The tab's state on a client

What the tab shows (pak export of `PC_GarbageDelivery_WBP`): it holds the same `WBP_ShopOrder_Animation` (`UPC_DeliveryStatus`) as the products, fuel and painting rows, set up with the `Garbage` row of `DT_TruckDelivery` (`TrashTruck_BP_C`; `InitializeDeliveryStatus('Garbage')` again after a gamepad order). Its `CheckForDeliveryStatus` (impl 0x141486e60) asks `GSSGameState:DeliveryStatus` (event thunk 0x14161f460), and `OrderGarbageCollector` (impl 0x1414b6a40) refuses on the same call, as `OrderPainting` does (`services.md`). `Delivery Status Old` (pak export of `GSSGameState_BP`) says "delivery" when the class is in the local `AIManager.ComingVehicles` or any vehicle of the class is in `GSSGameState.Vehicles`, and hands back its driver's `CurrentActiveTask`, which picks "On the way" or "Returning". The truck's driver gets `GoToGarbage_C` then `GoToHome_C` (`AIManager_BP_C:SetupDeliveryCars`, `IsGarbageTruck` branch). A client's replica isn't in its `Vehicles` and the truck is only in the host's queue, so before this the client's tab said "Waiting for an order" while the host's truck was queued or out.

Now it works like the painters (`services.md`, "The tab's state on a client"):

- **Host:** `queued_kinds` reports a `TrashTruck_BP_C` in its `ComingVehicles` as bit 8 (`k_coming_garbage`) of `DeliveryComing` (135), on change and to joiners. Log `delivery queue: products truck not queued, fuel tanker not queued, painters' truck not queued, garbage truck queued`.
- **Client:** the truck counts as coming while the host has it queued, and while the host's garbage collector (a `CustomerSpawn` with `vehicle_class` `TrashTruck_BP_C`; `GarbageCollector_NBM_C` is a `Delivery_Base_C` like the painter) runs `GoToGarbage_C` or has no task yet; held 3 s like the other kinds. While coming, `DeliveryStatusShow` keeps one `TrashTruck_BP_C` in the client's own `ComingVehicles` (log `PC delivery status: showing the host's garbage truck`, then `... the host's garbage truck is no longer coming`), so the tab shows the host's state and the client's own `OrderGarbageCollector` refuses with the game's message.
- **Mouse click while shown:** the block hook lets the game's call run (log `the host's garbage truck is on its way, as this PC shows; the game refuses this order itself`); the game refuses with "Ordering is impossible - Delivery on the way". The post hook then sees the truck shown and doesn't ask the host (log `this game refused its own order, as the host's garbage truck is on its way; the host isn't asked`), which is also what a gamepad press does while the truck is shown.
- **The client's own entries are swept:** unlike the painters' truck, other `TrashTruck_BP_C` entries are taken out by `DeliveryStatusShow` like the products truck's and the tanker's (`PC delivery status: took N stale TrashTruck_BP_C out of ComingVehicles; nothing on a client sends it`). A garbage order is free and the gamepad's post hook asks the host whatever is in the queue, so nothing needs the client's own entry, and the sweep at the session's end keeps a leftover order from sending an empty truck once the client's spawn tick runs again. `TrashTruck_BP_C` has no event graph (only `IsGarbageTruck`), so the replica truck never adds its class. `drop_local_truck` stays for when the status isn't shown (customer sharing off) and only takes an entry beyond the one shown.
- **Difference to the host:** `Delivery Status Old` counts any live truck, so the host's tab keeps showing the delivery while its driver drives home (probably as "Returning from the gas station.", *hypothesis*: the native picks the text from the returned task), and the host refuses a client's order until the truck has left the map (`truck_out`); the client's tab says "Waiting for an order" as soon as the container is emptied. A click then gets "The garbage truck is already on its way".

### Implemented: graffiti look (`game/maintenance/Graffiti`)

`LitterSpawn` ends with a list of at most one `LitterDecal`, filled for `DenisDecal_C` and its child `BikerDecals_C`. It holds what `FSavedInteractableDecals` keeps for a decal, plus what the Blueprint reads in `ReceiveBeginPlay`:

| Field | From |
|---|---|
| `array_index` (i32, -1 to 999) | `ADirtyDecal.ArrayIndex`, the material pick (`DecalArrayIndex` in the save) |
| `red`, `green`, `blue`, `alpha` (f32) | `ADirtyDecal.Wall_Colour` |
| `decal_pos`, `decal_rot`, `decal_scale` | the `DecalComponent`'s `RelativeLocation`, `RelativeRotation`, `RelativeScale3D` (`DecalRelativeTransform` in the save) |
| `decal_size` | `UDecalComponent.DecalSize` |
| `sort_order` (i32) | `UDecalComponent.SortOrder` |
| `on_wall`, `fake` | `ADirtyDecal.SpawnedOnWall`, `DenisDecal_C.Fake` |
| `has_wall`, `wall_pos` | the `ACustomizationHousePart` whose `InteractableDecals` lists the decal, by its location |

The drawn size is mostly the actor's own scale, which goes in `LitterSpawn.scale` like any litter. `Denis_PaitingWall_C:Decalspawn` spawns the decal at the wall's `BackArrowBrush` with `MakeTransform(..., (1, 3, 3))` for both `BeginDeferredActorSpawnFromClass` and `FinishSpawningActor`. The root is the native `OverlapBox`, and the `DecalComponent` hangs under it with the class defaults `DecalSize` (15, 30, 30), `RelativeScale3D` (1.75, 1, 1) and `RelativeRotation` (-90, 540, 1260) (the `DenisDecal` CDO in the pak). Nothing changes the size later: the ubergraph only sets the material, its `DenisDecal` and `ColorTweak` parameters and the visibility.

- **Host:** when a scan names a new graffiti decal it reads the look and searches the walls once; a joiner's snapshot reads them again. A look that would fail the message checks is left out, and the copy then rolls its own material.
- **Client copy:** spawned deferred, with `ArrayIndex`, `Wall_Colour`, `SpawnedOnWall`, `Fake` and the decal component's relative transform, size and sort order written before `FinishSpawningActor`, so `DenisDecal_C:ReceiveBeginPlay` takes the host's material instead of rolling. The native root has already registered the component by then, so those values show once the copy is placed and `SetActorScale3D` gives it the host's scale. Until the 2026-12-11 fix that call used the parameter name `NewScale` instead of `NewScale3D`, failed without a word, and every copy stayed at scale 1: graffiti showed a third of the host's height and width (Joel's 01:34 test). The client now logs `graffiti N made here, scale (...)` with the values read back from the copy, to compare with the host's `graffiti look` line. Then `CustomizationHousePart:AddDecal(DennisDecal)` on the wall within 50 cm of `wall_pos`, so the wall lists it.
- **Painting over:** `CameraSnapPoint_C` destroys every decal its wall lists. On a client the copy is then missing from the next scan and goes to the host as action 40, which removes the host's decal and sends `LitterGone` to the others; on the host the decal's removal is a normal `LitterGone`. So the decal clears everywhere without forwarding the painting itself. The wall's new colour goes through the wall paint sync below.
- **Fake decals:** a vanished copy whose `fake` is set is forgotten on the client without action 40; the host's own copy goes away by itself and is sent as `LitterGone`.

From the `DenisDecal_C` ubergraph: an `ArrayIndex` above -1 is kept (clamped to the last material) and only -1 or less rolls `RandomIntegerInRange`; a `Fake` decal hides its `DecalComponent` and calls `DestroySelf` on a 2 s timer. The actor itself stays unhidden, so a scan inside those 2 s can still name it.

Hypothesis: Dennis's wall has `AddDecal` called within the first second (else the look goes out with no wall). `Decalspawn` calls it right after `FinishSpawningActor`, so it should.

### Implemented: wall paint (`game/building/WallPaintShare`, `Walls`, `core/sync/WallPaintSync`)

`WallPaint` (230, host to all) and `WallPainted` (231, client to host), each one wall side: the wall's `NetId`, `u8 side`, and the side's paint (durability, max, colour, colour type, wallpaper path). Runs with `[Sharing] ShareBuilding`.

- **Walls are shared actors.** The host tracks every `CustomizationHousePart` in `EntityRegistry` while the sync runs; level walls bind by path, run-time ones (hammer edits) by class and position.
- **Each machine paints in its own game** and sends a repaint once, when it is finished: its paint hasn't changed for 1.5 s with no paint minigame open on that wall, or it reached full durability. A repaint is a new colour, type or wallpaper, or durability going up. The host broadcasts its own (`WallPaint`); a client reports its own (`WallPainted`), and the host applies it and sends it to everyone but that client.
- **Wear isn't sent.** Durability falls by about 100 of 75,000 a game hour on every machine alike. Paint is applied only for a different look or a fresh coat (more durability than 5 percent of the maximum), never for a wear gap.
- **Durability is the paint progress.** During the minigame (`CameraSnapPoint_C`) durability climbs from 1 to the maximum, and it seems to drive the painted area in the shader (Joel's first test, 2026-12-04: re-applying it every 0.5 s made the edge jitter). So nothing is applied to a wall while a `CameraSnapPoint_C` targets it on that machine (`TargetCustomizationPart`), or while a repaint there isn't finished: a client holds the host's paint, and the host holds a client's report until its own painting ends.
- **Joiners** get every side not being repainted; the joiner applies only sides whose look differs.
- **Applying:** the finished values are written into the side's entry, then `LoadWallColor(Side, Current, Max, Colour, Type, WallpaperInstance)`, the call a save load makes, then the values again. A wallpaper's material comes from the side's `DynamicMaterial.Parent` (falling back to `MaterialWallpaper`) and is loaded by path on the other machine; `MaterialWallpaper` is written too.
- **A client's look** is put back to the host's when it has differed for 3 s and isn't being painted there.

Hypotheses for the first two-player test:
- `LoadWallColor` redraws a wall that is already loaded, including a switch between paint, metallic and wallpaper.
- The minigame writes the new colour into `DynamicMaterials` (seen in the first test: colour at once, durability rising from 1 to 75,000).
- A finished coat applied with `LoadWallColor` shows the whole side painted, with no partial edge.
- The jittering paint edge Joel saw after painting (2026-12-04) also happens in solo play with no session, so it is the game's own look, not the sync.
- The side's MID parent is the wallpaper material instance for `WALLPAPER`.

### Implemented: register wear (`game/maintenance/RegisterWearShare`, `CashWear`, `core/sync/RegisterWearSync`)

`RegisterWear` (212, host to all: register `NetId`, `current`, `max`, `critical`, look) and `RegisterWorn` (213, client to host: register `NetId`, `delta`, `critical`, look). The look is the dirt overrides on the register's `ConveyorBeltMID` and `ScannerMID`. Registers are the `CashShop` actors `EntityRegistry` already names. Runs with `[Sharing] ShareCustomers`, like the rest of maintenance.

- **Where wear happens:** a checkout runs on the machine of the player serving (`shop.md`, remote checkout), so a client serving a host customer wears its own register, not the host's. The sponge also runs only in the game of the player in the register view. So every machine polls its own registers.
- **Host:** reads `CurrentDurability`, `MaxDurability` and `bDurabilityIsUnderCriticLevel` of every register 5 times a second and broadcasts `RegisterWear` on change; joiners get one per register. The poll is also the rate limit: the sponge changes the value every frame, and at most 5 messages a second go out per register. A change on its own (a scan) is reliable. A change within half a second of the one before (the sponge) is unreliable, and when they stop the value is sent once more reliable (`core::StreamSettle`). Every `RegisterWear` carries the host's `seq`, and a client drops one that is not newer than the last it took for that register, since the two channels are not ordered against each other.
- **Client:** the same poll. A change its own game made since the last known value (a scan, the sponge) goes to the host as a delta with the flag its game ended on. Nothing is reported for a register until the host's first value for it arrived.
- **Host, on a report:** adds the delta to its own value (kept between 0 and the maximum), takes the client's critical flag, applies it, and the next poll sends the result to everyone, the reporter included.
- **Client, applying:** the host's value is applied only when it differs and the client's game changed nothing for 1 s, so a scan or sponge in progress isn't pulled back by an older answer. The applied value becomes the new baseline, so it is never reported back.
- **Dirt look:** the belt dirt is not drawn by the Blueprint. The native code sets parameters on `ACashShop.ConveyorBeltMID` (0x06F8) and `ScannerMID` (0x0700) as its own scan or sponge changes the durability, and no UFunction redraws them from the value. `DurabilityUpdate` with either `DirtyEffect` left the host's belt clean after a client's scans (Joel's tests, 2026-12-10). So the machine that changed the register sends every colour and scalar override of both materials with its report, the host sets them, and the host's broadcast carries its own (now matching) overrides. Names with speed, pan, offset, time, distance or scroll in them are left out, as they would move the belt rather than dirty it (`core::dirt_only`). The parameter names are not known yet; the first send logs them.
- **Applying (both sides):** writes the three values, sets the dirt look when one came with them, then calls `DurabilityUpdate(DirtyEffect, current, max)` with `DirtyEffect` true when the value fell (as the game's own scan passes) and false when it rose (as the sponge passes), and `BP_DurabilityDroppedBelowCriticVal` or `BP_DurabilityRoseOverCriticVal` when the critical flag flips.
- **Logs** (`[GSSCoop/register]`): host `register N (CashShop_BP_2) is at X of Y; the players get this value`, `sent player N the wear of K register(s)`; both `register N (...) set to ...: X of Y (was Z)`, with `, called BP_Durability...` when the flag flips; `the game redrew ... with DirtyEffect=...` once per value; `register N (...) dirt: belt Name=V, ...; scanner ...` once per register on the sending side, and `register N (...) took K dirt value(s) from ...` once per register on the applying side (with `; it has no ConveyorBeltMID` if the material is missing). Per message with `ExtraLogging=maintenance`.

Hypotheses for the first two-player test:
- **Settled (Joel's test, 2026-12-04):** `DurabilityUpdate` draws the dirt, and calling it with `DirtyEffect=false` redraws it on the other machine. The game itself passes `false` at load (1000 of 1000) and `true` on a scan (985 of 1000), so `true` is likely the one-off wear effect.
- The critical flag is the native's `bDurabilityIsUnderCriticLevel` and the two `BP_` events only change the look (or show a warning); calling them on a machine that did no scan does nothing else.
- Nothing but the local player changes a client's register. Workers still run on clients (see trash bins above); if a client's cashier employee wears its register, that is reported like a scan and counted twice.
- The durability isn't saved (`FSavedCashShop` has no field for it), so after a load both machines start at the same default and the host's value follows at once.

## Randomness

- `AICharacterBase:SpawnTrashByCustomer` (native): drop chance and class (`TrashDropChance`, `GetRandomTrashItemClass`, `GetRandomToiletTrashItemClass`) (hypothesis).
- `AIHumanBase_BP_C:ExecuteUbergraph_AIHumanBase_BP`: `KismetMathLibrary:RandomIntegerInRange`, `KismetMathLibrary:RandomFloatInRange` (next to the footprint logic; which branch is unknown).
- `Dirty_Feet_C:ExecuteUbergraph_Dirty_Feet`: `KismetMathLibrary:RandomIntegerInRange` (decal material, cosmetic but visible).
- `Event_Denis_C:ExecuteUbergraph_Event_Denis`: `KismetMathLibrary:RandomIntegerInRange` (spawn choice); `UDenisTask:FindWallToPaint` (native, wall pick, hypothesis).
- `DenisDecal_C:ExecuteUbergraph_DenisDecal`: `KismetMathLibrary:RandomIntegerInRange` (graffiti material). A client copy gets the host's `ArrayIndex` before BeginPlay.
- No `RandomStream` use in any maintenance class.

## Open questions / next traces

- [ ] **Trace:** customer litter and footprints. Level 2 save, station open, stand near the shop for 5 minutes with GSSTracer and parameter logging on. Unmute or whitelist `AICharacterBase:SpawnTrashByCustomer`, and watch `AICharacterBase:SpawnDirtyActorByCustomer` (argument class), `GSSGameState:GetRandomTrashItemClass`, `GSSGameState:GetTrashDropChance`, `DirtyDecal:OnOverlapBegin`, `AICharacterBase:UpdateCharacterDirtyStatus`, `AICharacterBase:CheckIsDirty`, `GSSGameState:UpdateHappyAngry` (`SourceOfRenown`). Poll `GSSGameState:GetDirtyStatus` once a second.
- [ ] **Trace:** broom. Pick the broom on the tool wheel and sweep footprints until the meter drops. Watch `PlayerCharacter_BP_C:SpawnTool`, `GSSPlayerCharacter:SpawnPlayerItem` (the broom BP class name), `InteractableDecal:SetBeingCleaned`, `00_DirtyActor_C:ReceiveDestroyed`, `StatKeeper:AddValue`, `Dirty_Widget_C:OnDirtyLevelUpdated_Event_0` (arguments). Run `scripts/dump-game.ps1 -Full` while holding it so its BP gets bytecode.
- [ ] **Trace:** trash bag on loose litter. Bag several small items on the ground. Watch `BigTrashBag:AddNewTrash`, the `BigTrashBag.OnTrashDestroyed` delegate, `00_TrashItem_C:FlyToBag`, `TrashItemBase:TimedDestroyTrash`, `00_TrashItem_C:ReceiveDestroyed`.
- [ ] **Trace:** register wear to the block point. Serve customers until the register looks dirty, with parameters on. Watch `CashShop_BP_C:DurabilityUpdate` (all 3 arguments), `CashShop_BP_C:BP_DurabilityDroppedBelowCriticVal`, what refuses to scan, then the sponge until `BP_DurabilityRoseOverCriticVal`. Then save, reload, and read `ACashShop.CurrentDurability` with CoopProbe to see whether it persists.
- [ ] **Trace:** toilet. Wait for a `TakeToilet_C` customer (or raise `ToiletPercent` with CoopProbe). Watch `TakeToilet_C:StartTask`, `TakeToilet_C:FinishBeginTask`, `AICharacterBase:SpawnDirtyActorByCustomer`, `GSSGameState:GetRandomToiletTrashItemClass`, the WC meter, `GSSGameState:UpdateHappyAngry`; then clean the toilet and note the tool.
- [ ] **Trace:** graffiti. Wait for Dennis (or set `GlobalEventSubsystem.ForceSpawnDenis`). Watch `Event_Denis_C:SpawnDenis`, `DenisTask:FindWallToPaint`, `DenisDecal_C:ReceiveBeginPlay`, `CustomizationHousePart_BP_C:AddDecal`. Then try the broom on it, then paint over it (`GlobalEventSubsystem.OnDenisDecalPaintedOver`).
- [ ] **Trace:** garbage truck. Order it on the PC with a full container. Watch `PC_GarbageDeliveryTab:TryOrderGarbageCollector`, `GoToGarbage_C:StartTask`, `TrashBin:EmptyTrash`, `GSSPlayerState:SubtractMoney` or a native spend.
- [ ] **Trace:** wall painting (settles the hypotheses above). Single player, GSSTracer with `[Params] Functions` = `CustomizationHousePart:ChangePaintType, CustomizationHousePart:SetWallColour, CustomizationHousePart:PaintingWall, CustomizationHousePart:SetWallEndColor, CustomizationHousePart:LoadWallColor`. Paint one wall side a new plain colour, then a metallic one, then a wallpaper, with a pause between; save as `research/traces/YYYY-MM-DD_wall-paint.log`.
- [ ] **Trace:** wall paint wear. Skip several game hours and read `ACustomizationHousePart.DynamicMaterials` durability each hour. Watch `CustomizationHousePart:OnTimeUpdated_Hours`, `CustomizationHousePart:RefreshPaintDurability`.
- [ ] **Trace (co-op):** with `ShareCustomers` on, count `Dirty_Feet_C:ReceiveBeginPlay` and new `00_TrashItem_C` on host and client. Customer replicas have no AI controller but still tick `AIHumanBase_BP_C:ReceiveTick`, so they may litter locally today.
- [ ] Does `SavedDecals` hold dirt decals? Save with footprints on the floor, reload, and compare the `HouseDecals` count.
- [ ] Is `ACentralShop.DirtyClean` indexed by station level, and is the percent `count / tolerance` clamped to 1?
- [ ] Vacuum gun and plunger: base game or DLC only?

## Sources

- Traces (`research/traces/`):
  - `2026-12-01_pc-order-and-delivery.log`: litter spawn at 120.123 (lines ~3127-3134)
  - `2026-12-01_customer-visit-angry.log`: footprints at 76.769 and 77.053 (lines ~863-869)
  - `2026-12-01_close-station-sign.log`: footprint at 8.983 (line 273), customer overlaps with litter at 4.983 and 5.167
  - `2026-12-01_register-checkout-params.log`: per-scan `DurabilityUpdate`, 4.865 to 15.149
  - `2026-12-01_register-checkout.log`: sponge at 17.951 to 18.902 (lines ~729-762)
  - `2026-12-01_probe-reads-shelf-trash-time.log`: saved `CarWash_Trash_01_C` items
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`):
  - `GSS2.hpp`: `AGSSGameState`, `ACentralShop`, `AAICharacterBase`, `AInteractableDecal`, `ADirtyDecal`, `ATrashItemBase`, `ATrashBin`, `ABigTrashBag`, `ABroom`, `UBroomWidget`, `AVacuumGun`, `AVacuumProjectile`, `ACashShop`, `AToilet`, `UTakeTolietTask`, `UDenisTask`, `ACustomizationHousePart`, `ACarWash`, `ACarWashTrashVolume`, `ACarWashTrash`, `UPC_GarbageDeliveryTab`, `UTrashPenaltyDataAsset`, `UGlobalEventSubsystem`, `UEmployeeShiftsHelper`, `UGSSSaveGame`, structs `FCleanLevel`, `FCleanRange`, `FWallMaterialStruct`, `FSavedTrashItems`, `FSavedTrashBin`, `FSavedDecals`, `FSavedCashShop`
  - `GSS2_enums.hpp`: `ERenown_Reasons`, `EGSS_Stat`, `ECircularMenuChoice`, `EDecalType`, `EInteractableTaskType`
- Bytecode (`research/dumps/build-22000268-full/bytecode/`): `AIHumanBase_BP_C`, `Dirty_Widget_C`, `00_DirtyActor_C`, `Dirty_Feet_C`, `DirtyActor_PaintColor_C`, `00_TrashItem_C`, `TrashBin_Base_BP_C`, `TrashBinSmall_BP_C`, `Container_BP_C`, `Employee_Cleaning_C`, `GoToTrashBin_C`, `GoToGarbage_C`, `CashShop_BP_C`, `Toilet_BP_C`, `TakeToilet_C`, `Event_Denis_C`, `DenisDecal_C`, `CustomizationHousePart_BP_C`, `CarWash_Building_BP_C`, `CarWash_Trash_01_C`, `BP_ClearTrashVolume_C`
- Mod source: `mod/GSSCoop/src/game/SyncSystems.cpp` (`TrashBin` is a shared actor class), `core/sync/CustomerTasks.cpp` (`TakeToilet_C`), `game/maintenance/` (litter, bins, graffiti), `core/sync/LitterSync`, `core/sync/BinSync`.
- Bin and graffiti research (2026-12-04): `bytecode/TrashBinSmall_BP_C.txt` (`SimpleInteraction` spawns the bag with `BeginDeferredActorSpawnFromClass` and calls `EmptyTrash`; `CanBeInteractable` reads `CurrentCapacity`), `TrashBin_Base_BP_C.txt`, `GoToTrashBin_C.txt`, `Employee_Cleaning_C.txt`, `DenisDecal_C.txt`, `CustomizationHousePart_BP_C.txt`, `CameraSnapPoint_C.txt`; trace `2026-12-02_item-drop-throw-litter.log` 24.768 (the bag is spawned inside `SimpleInteraction`, after `EmptyTrash`); `GSS2.hpp` `ATrashBin`, `ADirtyDecal`, `FSavedInteractableDecals`, `ACustomizationHousePart`; `Engine.hpp` `UDecalComponent`, `USceneComponent`.
- Garbage tab on a client (2026-12-14): pak exports (`tools/AssetExport`) of `PC_GarbageDelivery_WBP`, `TrashTruck_BP`, `GarbageCollector_NBM`, `GoToGarbage`, `AIManager_BP`, `DT_TruckDelivery` and `WBP_ShopOrder_Animation`; `GSSGameState_BP` (`research/extracted/`); the shipping exe (build 22000268) for `UPC_GarbageDeliveryTab::OrderGarbageCollector` (0x1414b6a40), `UPC_DeliveryStatus::CheckForDeliveryStatus` (0x141486e60) and the `DeliveryStatus` event thunk (0x14161f460).
- Related docs: `interaction.md` (trash and bins), `customers.md` (spawns, replicas), `money.md` (popularity), `shop.md` (register), `orders.md` (paid orders)
