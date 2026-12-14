# Maintenance: dirt, trash, graffiti and repairs

> **Status:** syncing. Trash and dirt lying in the world ship (`game/maintenance`, message ids 150 to 153, action 40), trash in hands goes through item sync, bin fill and emptying are host-owned (messages 210 and 211, action 100), graffiti copies carry the host's look, wall paint is host-owned (messages 230 and 231), register wear and the sponge are host-owned (messages 212 and 213), and the car wash pump pressure and the cars in the wash stations are host-owned (messages 214 to 216, action 101); untested with two players. A client's replica car is set up for washing, shows the host's progress as painted-clean dirt, and the pistol is one player at a time (untested); the other player's pistol, spray and sound show on every machine (sixth pass, untested).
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
| `ACarWash` / `CarWash_Building_BP_C`, `ACarWashTrashVolume`, `ACarWashTrash` / `CarWash_Trash_01_C`, `ACarWashTrashSpawnLocation` | native / BP | Car wash pump pressure and the trash that clogs it. The washing minigame itself (`AWashableCarMesh`, `ACarWashPistol`) is a customer service, not maintenance |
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
| `ACarWash.CurrentWaterPressure` (0x0454), `CurrentMaximumWaterPressure` (0x0458), `PressureSinceLastSpawn` (0x0444) | float | Pump pressure and the trash spawn counter | washing, `SpawnTrash`, `OnTrashRemovedFromPump` |
| `ACarWashTrashVolume.PreviousAmount` (0x0258) | int32 | Trash count in the pump area | overlaps |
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

### Car wash trash (static)

Pressure drops while washing (`PressureLossPerSecond`). `ACarWash:SpawnTrash` drops a `TrashItemsToSpawn` class at an `ACarWashTrashSpawnLocation` (hypothesis: once `PressureSinceLastSpawn` passes `FCarWashDesignerSettings.TrashSpawnEveryXPressureUsed`; `WaterPressureLevels` holds one `MaxWaterPressure` / `TrashSpawnEveryXPressureUsed` pair per level, picked by `StationUpgraded(NewLevel)`, hypothesis). Trash inside `ACarWashTrashVolume` lowers pressure; removing it fires `CarWash:OnTrashRemovedFromPump`, and `OnCarWashPressureGoodAgain`. The probe trace shows 11 runtime `CarWash_Trash_01_C` items loaded from the save.

No Blueprint calls `SetWaterPressure`, `SpawnTrash`, `CarWashUsageNotification`, `SetPressureSinceLastSpawn`, `FinishCarWashGame`, `StartNonAutomaticWashing`, `ApplyBrushWashes` or `CalculateWashProgress` (bytecode grep), so they run native to native and a hook only sees them when they go through `ProcessEvent` (a delegate or timer). `CarWashDebug_WBP_C` only reads `GetCurrentWaterPressure`, `GetMaximumWaterPressure` and the trash count.

### Car wash cycle (static)

- **Customer:** `AIManager` rolls `ChanceCarWash`; the car spawns with `VehicleOptymalizeType` CarWash (3). Its task `GoToCarWash_C` (a `UCustomerRepairCar`) drives in, calls `CarWashStation:PutInCar(Vehicle)`, waits, then `CarWashStation:PutOutCar(Vehicle)`; it also fires `GlobalEventSubsystem.OnCustomerArrivedAtCarWash` and sets `CarWash.bFirstCustomerServed`. Only the host runs it (customer AI).
- **Station:** `ACarWashStation` (`CarWashStation_BP_C`) holds `CurrentVehicle`, the pistol (`Pistol` child actor), `WashedCarPosition`, the automatic machine (`AutomaticWashParts` child actor, `AutomaticCarWash_BP_C`) and `CarWashIsAutomatic` (the auto lever). `PutInCar` presumably starts `StartNonAutomaticWashing` or `StartAutomaticWashing` (native, not in any bytecode; hypothesis).
- **Hand wash:** the player picks up the pistol (`CarWashPistol:PickUpByPawn`, `PlayerCharacter_BP_C` calls `CarWashPistol:PrimaryAction`). Firing traces the spray (`WashLineTrace`) onto the car's `AWashableCarMesh` (the vehicle's `WashableCarMesh` child actor), which paints a dirt render target (`ApplyBrushWashes(WashUvs)`); `CalculateWashProgress` runs every `WashProgressCheckSecondsInterval`, and when `GetWashProgress` reaches `CarWashPercentTarget` the mesh fires `OnReachedWashTarget(ETaskResult)`. The station's `FinishCarWashGame(ETaskResult)` has the same signature, so it is most likely bound to that delegate (hypothesis); it pays (`MoneyPerCarWashed`) and lets the task go on.
- **Automatic:** `AutomaticCarWash_BP_C:StartAutomaticWashing` plays the `AutoCarWashSequence_C` level sequence (bound to the station) and its audio, and spins the brushes through a material parameter collection (`StartAutoCarWash` / `StopAutoCarWash`, `ElectricityValue` timeline). The end fires `DidEndAutomaticWashingDelegate(ETaskResult)`, again the signature of `FinishCarWashGame` (hypothesis). Pressure costs `AutomaticCarWashPressureCostMultiplier` more (hypothesis).
- **The dirt** is a render target per car (`UWashRenderTargetData`, `LowResDirtMapCaptureComponent`), so a car's clean patches can't be copied as values; only the strokes (`ApplyBrushWashes` UVs) or the end result could be.

### Car wash (traced)

Trace `2026-12-12_car-wash.log`, single player, car wash building at level 1 (set by the Host tools row), hand wash only. Times are seconds into the trace; the GSSCoop log of the same run (`gsscoop-pid31264-20261212-203926.log`) starts it at 20:40:02.

1. 74.734: `CarWash:SetWaterPressure(500)`, from the Host tools row "half" (the mod log has it at 20:41:16), not from the game. 199.419: `SetWaterPressure(100)`, the "low" row. The game itself never called it through `ProcessEvent`.
2. 86.181: left click on the station: `CarWashStation_BP_C:SimpleInteraction`, `Item:SimpleInteraction`, `GSS_InteractionManager:OnHandleActorUpdated(Actor=Pistol_CarWashPistol_BP_C_CAT_125)`, `CarWashPistol_BP_C:OnPickUp`. Putting it back (189.167) is the same click with `OnHandleActorUpdated(Actor=None)` and `CarWashPistol_BP_C:OnDroped`. `CarWashPistol:PickUpByPawn` never shows: it is called native to native.
3. 92.014: the customer arrives. `BTT_DoActionTask_C:ReceiveExecuteAI`, `GoToCarWash_C:StartTask`, `IteractableActorTask:FindAndAddAsCustomer`, `CarWashStation:PutInCar(MuscleCar_BP_C_2147479307)`, then `GSS_Notification_Manager:CreateNotification` (the side line). `StartNonAutomaticWashing` does not show (native, inside `PutInCar`).
4. 93.584 to 186.331: spraying. `PlayerCharacter_BP_C` calls `CarWashPistol:PrimaryAction(bPressed)` on each press and release; while it is held, `CarWashGauge_Big_BP_C:OnCarWashPressureUpdated` and `CarWashPistol_BP_C:UpdatePistolGauge` run every frame (muted after 3 calls). `ApplyBrushWashes`, `CalculateWashProgress`, `CarWashUsageNotification` and `SetPressureSinceLastSpawn` never show.
5. 155.314 and 222.532: pump trash. `CarWash_Trash_01_C:ReceiveBeginPlay`, then `CarWashTrashVolume:OnOverlapBegin` on `CarWashTrashVolume_1` in the same frame. `SpawnTrash` itself never shows. Each piece came after about 50 s of spray held down (49.9 s both times, summed from the `PrimaryAction` presses), and the second came while spraying an empty bay (201.212 to 228.348, no car until 288.603), so the pump counts spray time, not dirt washed off. The volume is in `Undergound_Chamber` (the sewer, object dump) and the spawners in `CarWash_TrashSpawners`, so in a save without the sewer open the trash lands where no player sees it.
6. 185.020: `CarWashStation:FinishCarWashGame(TaskSuccess)` at the top of the stack (no Blueprint caller, so through `ProcessEvent`: the mesh's `OnReachedWashTarget` delegate), then `QuestChallengeManager:StatUpdated`, `AIHumanBase_BP_C:Task Result(GoToCarWash_C, CARS_WASHED, TaskSuccess, money=150)`, `GSSPlayerState:AddMoney(CAR_WASH, 150)`, `GSSGameState:UpdateHappyAngry(CARS_WASHED)`, `GoToCarWash_C:FinishBeginTask(TaskSuccess, Finished)`, `CarWashStation:PutOutCar`, the side line updated, and the customer's `GoToHome_C`.
7. 361.754: `CarWashLever_BP_C:DisplayInteractionInfo`. That lever is the open and close lever (`TurnOnOffStationLever`, `GlobalEventSubsystem.OnCarWashOpenStateChanged`); the automatic one is `AutomaticOnOffLever`, which `CarWashStation_BP_C:UpdateLeverVisibilityStatus` shows by the station's `CurrentActorLevel` (`NotEqual_IntInt`), so it is most likely missing at level 1 (hypothesis).

What this settles for the mod:
- `FinishCarWashGame` goes through `ProcessEvent`, so `CarWashShare`'s client block and the host's finish hook both see it.
- `SpawnTrash` and `PickUpByPawn` never do, so `ClientAuthority`'s `SpawnTrash` rule and `StationLocks`' `PickUpByPawn` block never fire. What stops them is elsewhere: a client's pump counter is reset by the pressure poll, and a second pickup is refused by the station's `SimpleInteraction` hook, which is the pickup click.
- Pump trash is driven by spray time, so a client spraying an empty bay still uses the host's pump through `CarWashUsed`, as intended.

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
| `CarWash:SpawnTrash` | block (client) | **Used** as a `ClientAuthority` rule; only fires if the game calls it through `ProcessEvent` (hypothesis), so a client's `PressureSinceLastSpawn` is also kept at 0 |
| `CarWash:SetWaterPressure`, `CarWash:CarWashUsageNotification` | call | **Used:** the client applies the host's pressure with `SetWaterPressure`; the host runs a client's washing through `CarWashUsageNotification(seconds)` |
| `CarWashStation:FinishCarWashGame` | block | **Used:** host counts each car once and skips a second finish; client always skips it and asks the host (action 101). Fires only if the game reaches it through a delegate (hypothesis) |
| `PC_GarbageDeliveryTab:TryOrderGarbageCollector` | block, post | **Used.** Client: the PC button's call is skipped and sent as action 190; the gamepad's call (from Blueprint) runs and is sent too |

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
| Car wash pressure and pump trash | host | **Done:** `CarWashState`; a client's washing is reported (`CarWashUsed`); trash comes as litter |
| Car in the wash, its progress and the finish (pay, customer leaves) | host | **Done:** `CarWashCar`; a client's clean hand wash asks the host (action 101) |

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

- **What counts:** every live, shown actor of `ATrashItemBase` (litter, full bags `Trash_FinalProduct_C`, car wash trash, empty bottles) and `ADirtyDecal` (footprints, stains, puddles, graffiti `DenisDecal_C`). Each machine finds them with `FindAllOf` once a second (`LitterActors::scan`). `ADecalToPaint` (painted DLC decals) is left out.
- **Host:** names every piece it finds with an id from the entity id space and broadcasts `LitterSpawn` (class, pose, scale). A named piece missing from a scan (picked up into a bag, swept, destroyed by an employee, a bin, the garbage truck) goes out as `LitterGone`. Joiners get a `LitterSpawn` per piece at its pose now, then `LitterSynced`.
- **Client:** pairs each host piece with an unnamed actor of its own of the same class within 50 cm (the save both loaded), else spawns one from the class (`ReplicaSpawner`) at the host's pose and scale. After `LitterSynced`, anything of its own the host did not name is destroyed: the host cleaned it after its last save.
- **Cleaning on a client:** a named piece that disappears from the client's scan is reported with action 40; the host destroys its own copy and broadcasts `LitterGone`. The client forgets the piece at once, so a denied clean (the host already lost it) needs nothing more.
- **Trash a client makes itself** (a full bag out of a bin or the bag tool, an empty bottle, car wash trash): a loose, unnamed piece that has waited 2 s for a host name is sent as `LitterAnnounce` with a token. The host pairs it with an unnamed copy of its own within 1 m (item sync may have made one) or spawns it, then broadcasts `LitterSpawn` with the token, and the client binds its own actor by the token. A piece in the client's hand is left to item sync and named once the host's copy appears.
- **Client spawn rolls:** customer and car replicas call `SpawnTrashByCustomer` and `SpawnDirtyActorByCustomer` every frame but dropped nothing in a 300 s client trace (`rng.md`), and both are natives called from `AIHumanBase_BP_C`'s ubergraph, so they can't be blocked (ADR 0002). No `k_rules` entry was added. If replica litter ever shows up, it would be announced like a player's; the fix then is to block `AIHumanBase_BP_C:ReceiveTick` on replicas.
- **In hands:** `ItemActors::is_shared` now takes `ATrashItemBase` as well as shop products, so trash and full bags a player picks up, carries, drops or throws show for everyone through `ItemSpawn` to `ItemGone`. The copy item sync uses is the litter copy lying at the same spot (`find_loose`, 25 cm).
- **Pieces item sync moves are skipped.** An unnamed piece in a hand or in the air (`ItemShare::moving`: this machine moves it, or its copy follows another player's stream) is left out of the scan on every machine. Before, a copy item sync had spawned (no lying copy within 25 cm) was a stranger to the litter scan: the host named it at once, and a client announced it 2 s later, wherever it was at that moment, and the other machine spawned a static litter copy there with no physics. In the 2026-12-11 23:30 test every client pickup the host had no copy for was followed within about a second by `host pieces: 0 matched to this game's own, 1 spawned` on the client (39:31.664 item 642 then 39:32.516, 55.321 656 then 56.516, 40:04.179 661 then 04.515, 40.267 677 then 41.515, 44.841 679 then 45.518, 48.137 685 then 48.514, 52.026 688 then 52.523): a bag left hanging at the client's own hand. The client's replica of host item 652, spawned at 39:51.170, was announced as new litter at 39:53.518 (`this game made a Trash_FinalProduct_C at (4254, 12536, -760)`), and host items 652 and 669 were picked up at exactly the mid-air spots (`(3389, 12418, -636)`, `(3462, 12524, -622)`) the client had announced as litter 646 and 658.
- **New pieces are named once still.** A stranger is named (host) or announced (client, after its 2 s wait) only when it lies within 5 cm of where the previous scan saw it (`LitterSync::settled`), so a bag still falling out of a bin is named where it lands, not in the air. Only the first pose is ever sent, so a piece named mid-fall used to hang there on the other machines.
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
- **Naming bins:** bins get their ids from `EntityRegistry`, which rescans every 2 s (bins in sublevels that stream in later are named then). `EntityRegistry` skips actors being placed, but only shelves and decorations: every placeable actor inherits `bIsGhost` / `bConstructionMode`, and after that skip was added the host named 0 bins in the 2026-12-04 03:07 test (`sent player 2 the fill of 0 trash bins`). `BinShare` logs `N trash bins have ids` whenever the count changes, and warns once if the world has bins but none has an id.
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

### Implemented: car wash (`game/maintenance/CarWashShare`, `CarWashParts`, `core/sync/CarWashSync`)

`CarWashState` (214, host to all: `pressure`, `max_pressure`), `CarWashUsed` (215, client to host: `used`, `drop`), `CarWashCar` (216, host to all: `station_pos`, `vehicle` `NetId`, `flags` automatic 1 / done 2, `progress` 0 to 100) and action 101 (`k_action_car_wash_done`, entity = the car). Runs with `[Sharing] ShareCustomers`, since the cars in the wash are the host's customers. The pump is the one `CarWash` actor; stations are every live `CarWashStation`, matched on the client by the nearest one within 5 m of the host's.

- **Pressure, host:** polls `CurrentWaterPressure` and `CurrentMaximumWaterPressure` 5 times a second and broadcasts them on change; joiners get them once. Like `RegisterWear`, a change on its own is reliable, a run of changes (someone washing) is unreliable with the resting value sent once more reliable, and `seq` lets a client drop a stale one. The value also goes out unreliable every 5 s whether it changed or not.
- **Pressure, client:** its own washing runs in its own game, so the poll reads `PressureSinceLastSpawn`, sends anything above 0 as `CarWashUsed` (with how far its gauge fell since the last poll), and writes the counter back to 0. The counter never reaches the trash threshold, so the client's game drops no pump trash of its own (hypothesis: the spawn is driven by that counter); the host's trash arrives as litter. The host's pressure is applied with `SetWaterPressure` (after writing the maximum) once the client used none for 1 s.
- **Pressure, host on a report:** calls `CarWashUsageNotification(used / PressureLossPerSecond)` on its pump, so its own game lowers the pressure and spawns trash when due. If that changes neither the pressure nor the counter, it adds the use with `SetPressureSinceLastSpawn` and lowers the pressure by the client's drop instead (logged once which way it went).
- **Cars, host:** polls every station's `CurrentVehicle`, names it by the customer car's id, and sends `CarWashCar` when the car, the flags or the progress (5 % steps, the car's `GetWashProgress` over `CarWashPercentTarget`) change.
- **Cars, client:** writes the replica car into its own station's `CurrentVehicle` (and clears it when the host's is empty or done), so its pistol can wash the replica (hypothesis; nothing else runs for it). For a hand wash it polls the replica's progress and, once it reaches the target, asks the host with action 101. For an automatic wash it calls `StartAutomaticWashing` on its own machine once per car, so the brushes, sequence and sound play there too (hypothesis).
- **Finishing:** `FinishCarWashGame` is blocked on clients, since the pay and the customer are the host's (a client's own finish, if it fires, becomes the same action). The host accepts the action if the car is in one of its hand-wash stations and not finished yet, and calls `FinishCarWashGame(TaskSuccess)`. Each car counts once on the host: the game's own finish after a client's is skipped, so a car is never paid twice.
- **Logs** (`[GSSCoop/carwash]`): host `the pump is at X of Y; the players get this value`, `CarWashStation_BP_2: car N, hand wash, 0%`, `the host's game finished washing car N`, `player P washed car N clean; the host finished it`, `player P used X of pump pressure; applied through CarWashUsageNotification` (or `by hand`), `sent player P the pump pressure and K wash station(s)`; client `host wash station: car N, hand wash, 0%`, `host car N is in CarWashStation_BP_2 here`, `pump set to the host's X of Y (was Z)`, `car N is washed clean (...); asking the host to finish it`, `the host finished car N`, `host car N is in the automatic wash; started the machine here`. Per message with `ExtraLogging=maintenance`.

- **HUD line, client (`QueueNotifications`):** the host's `GoToCarWash_C` task makes the "Customer at [CAR WASH]" side notification (`ENotificationType::CarWash`, 0) through `GSS_NewHud:GetNotificationManager` / `CreateNotification`. Replicas run no tasks, so a client never had it. With `ShareCustomers` a client keeps that line at the number of host customers whose task is `GoToCarWash_C` and whose replica car is in one of its wash stations, and the garage line (1) at `GoToCarRepair_C` customers whose replica car is on one of its lifts. The host's game adds the line in the task's `StartTask`, which runs when the car arrives (`2026-12-03_host-station-open.log` 87.422: `BTT_DoActionTask`, `GoToCarRepair_C:StartTask`, `CarLift_BP_C:PutInCar`, `LoadLift`, `CreateNotification`), and takes it away when the task ends; counting the task alone showed the line from the spawn (two-player test 2026-12-10). The client's lifts and stations get the host's cars from `GarageCar` and `CarWashCar`. Logs every change: `HUD notification for the garage shown for the host's customers (N)`, `... now counts the host's customers (N)`, `... removed (no host customers there)`. A new line starts at 1 (its `Construct` calls `UpdateNotification(1)`), so `now counts` follows `shown` only for a count above 1; how the amount is read and set is in `customers.md` ("`SideNotification.Amount`"). The car wash side (`PutInCar` in `GoToCarWash_C:StartTask`) is read from the bytecode, not traced.
- **Removing a side line:** `GSS_Notification_Manager:RemoveNotification` alone took the line out of `Notifications` but left the widget on screen, so the next `CreateNotification` stacked a second "x1" line under it (two-player test 2026-12-10, garage). `notice::remove` now also calls `RemoveFromParent` on the line, and `QueueNotifications` removes any second line of a kind it finds (`removed N extra HUD notification line(s) for the garage`).

First two-player test (2026-12-04, built mid-session with the Host tools level row):
- The pistol couldn't be picked up on either machine. The station and lever check `IsGameplayStuffUnlocked`, and the save had `UnlockableGameplayStuff.CarWash` locked; the level row set no tags. Fixed by the unlock-tag sync and the tool rows (`building.md`, "Implemented: unlock tags").
- The client saw the host's car in the bay (`host car 401 is in CarWashStation_BP_2 here`), but not the "Customer at [CAR WASH]" line, fixed above. Whether the driver sits visibly in the car on the host, and so should on the client, is unchecked.

Second two-player test (2026-12-04, after the station fix above):
- **Reported:** the client sees the host's car in the bay, but cleaning the dirt does nothing there (the host's works), holding shift does not show the dirt view on the client, and both players could hold the pistol at once.
- **Cause of the first two (hypothesis, from the code and the log, not yet traced):** the replica car is spawned with the host's `VehicleOptymalizeType` before BeginPlay (`CarReplicas::spawn`), so its `WashableCarMesh` child actor exists, but nothing ever ran the station's `PutInCar` or `StartNonAutomaticWashing` for it; the mod only wrote `CurrentVehicle`. `AWashableCarMesh` has no start function of its own (`WashableCarMesh_BP_C` only captures the scene on BeginPlay), so the dirt material, the render target and the brush materials (`DynamicMaterialForWashing`, `DynamicBrushMaterialInstance*`, `bUseCachedMainMaterialOnStartWashing`) are most likely set up by the station when the car is put in. The client log shows no wash setup call at all (`host car 406 is in CarWashStation_BP_2 here` and nothing else). The shift view (`CarWashPistol:ExtraAction`, then `ShineMaterial` / `StopShiningMaterial`, `OnShineMaterialEnabled`, `CarWashParamCollection`) reads the same material state, so it most likely fails for the same reason (hypothesis). Also possible: the pistol's `OwningStation` link is empty on the client (checked and repaired below).
- **Cause of the third:** nothing watched the pistol; the register and pump locks did not cover the car wash.

### Implemented: car wash look and pistol lock (second pass)

- **Replica setup, client (`CarWashShare::client_start`):** once per car, when the host's bay holds a hand-wash car and the replica sits in this world's station, the mod points the pistol's `OwningStation` back at the station if it differs, then calls the station's `StartNonAutomaticWashing` (hypothesis: that is the hand wash setup `PutInCar` does). The log line `host car N is in a hand wash; setup before: ...; pistol relinked yes/no; StartNonAutomaticWashing ok/failed; after: ...` lists, before and after, the pistol, its station link, the mesh, and whether `RenderTargetData`, `DynamicMaterialForWashing`, `DynamicMaterialForCalculating` and `DynamicBrushMaterialInstance` are set, so the next test shows which of them the call fills in. If the finish event fires from that call at a progress below the target, the client skips it and does not ask the host (`the game here finished a car wash at X of Y; skipped, not asked`).
- **Dirt follows the host's, client (`client_paint`):** the replica starts as dirty as any new car. As the host's `CarWashCar` progress rises (5 % steps) and when it sends `done`, the client paints the same share of the car clean through the game's own `WashableCarMesh:ApplyBrushWashes`, over a 32 by 32 grid of UV points taken row by row (`core::wash_strokes`, in batches of 128, one band of the texture at a time). It paints only what the local spray has not already cleaned (`GetWashProgress` against the host's percent), so a client washing the car itself is not overpainted. `done` paints the rest, so a car the host or another player finished looks clean on the client before it drives off. Hypotheses: the brush covers more than 1/32 of the texture width per point, so the grid leaves no gaps; the rows left clean part way through do not match the strokes the host really made (only the share does). Log: `car N painted from A% to B% clean like the host's (K points); progress here X of Y`, or a warning after 3 failed `ApplyBrushWashes` calls.
- **Spray of the other player:** still not synced. The host never sees a client's dirt cleaning either, only the finish (`CarWashDone`).
- **Shift view log:** post hooks on `CarWashPistol:ExtraAction`, `ShineMaterial` and `StopShiningMaterial` log the first 16 calls on each machine (`pistol ExtraAction (pressed): station CarWashStation_BP_2, car in it yes, in hand yes`). If the client logs `ExtraAction` but no `ShineMaterial`, the pistol's shine path stops before the material (look at the mesh setup line); if it logs neither, the key never reaches the pistol on the client (compare the player state).
- **Pistol lock (`game/shop/StationLocks`, no new message):** `CarWashStation` joined the shared entity classes, so every station has a net id on both machines, and `StationLocks` treats it as a third kind next to the register and the pump. Each side polls `CarWashPistol.bIsPickedUp` of its stations; picking the pistol up claims the station through the existing `LockClaim` (client asks the host, host claims itself), putting it down releases it (`LockRelease`), and the host frees a leaving player's stations (`on_left`) and everything on `stop`. A second player is blocked by two hooks, the station Blueprint's `SimpleInteraction` (`CarWashStation_BP_C`, most likely the click that takes the pistol; hypothesis) and the native `CarWashPistol:PickUpByPawn` (only blockable if the player's code reaches it through `ProcessEvent`; hypothesis). If both miss, the lock still wins: when the host's `LockState` names another holder while this player has the pistol, the mod calls the pistol's `PutDown` (`player P won CarWashStation_BP_2 while this player was already using it; put the pistol down`). A blocked pickup logs `CarWashStation_BP_2 is in use by player P`. The other machine shows the pistol as in use only through that message; the held pistol is not drawn there.

Third two-player test (2026-12-08, with `PutInCar` on the replica):
- The client's setup is now complete (`after: ... wash material 1, calc material 1, brush 1`) and its spray cleans the replica, but the host's car stayed dirty: nothing sent a client's partial progress, only the clean finish. Holding shift on the client still showed nothing.
- **Shift view, read from the exe** (build 22000268): `CarWashPistol:ExtraAction(bPressed)` only calls `ShineMaterial` or `StopShiningMaterial`. `ShineMaterial` broadcasts `OnShineMaterialEnabled(true)`, takes the station from the pistol's parent actor, then the car from the station's first queued customer (`Waypoints[0].AICharacterBase`, then `AICharacterBase.Vehicle`), not from `CurrentVehicle`. A replica has no customer in that slot, so it stops there. Otherwise it takes material slot 0 of the car's `WashableCarMesh.CarWashMesh`, and if that is a dynamic material it stores it in the pistol's `Mid` and sets the scalar `CarWashSense` to 20. `StopShiningMaterial` sets `CarWashSense` to 0 on `Mid`. Nothing touches `CarWashParamCollection`.
- **Also read from the exe:** `PutInCar` sets `CurrentVehicle`, turns the car's physics off, attaches it to `WashedCarPosition`, swaps the car's mesh visibility for the washable mesh, then calls `StartAutomaticWashing` or `StartNonAutomaticWashing`. `StartNonAutomaticWashing` only binds the mesh's `OnReachedWashTarget` to `FinishCarWashGame`; it sets up no material.

### Implemented: car wash progress to the host and the client's shift view (third pass)

`CarWashProgress` (221, client to host: car `NetId`, `progress` 1 to 100, in percent of the car's target), added to protocol 32.

- **Client, while its pistol is in hand** (the pistol here is only ever this player's): the replica's own progress goes to the host in 5 point steps once it is ahead of the host's (`washing host car N here: P% (X of Y); sent to the host`, then per step with `ExtraLogging=maintenance`). It does not paint the host's progress onto the replica meanwhile, since that is only the echo of its own washing; the host's `done` still paints the rest.
- **Host:** paints its own car that clean with the same `ApplyBrushWashes` grid as the client, from what it already painted (or its own progress) up to the client's share, at most 90 percent of the target, so the finish and the pay still come from the client's action 101 (`player P washed car N to Q%; painted it here from R% (K points)`). On action 101 it paints the rest of the car clean before `FinishCarWashGame`, and a car the host already finished is accepted instead of refused.
- **Grid share:** progress is a share of the car's target (`CarWashPercentTarget`, about 0.5), so a share of P percent now paints P times the target of the texture (`core::texture_percent`). The second pass painted P percent of the whole texture, about twice too much.
- **Shift view, client:** a post hook on `CarWashPistol:ExtraAction` does what `ShineMaterial` would for the car in the pistol's station: on press, `CarWashSense` 20 on the wash mesh's slot 0 dynamic material, stored in the pistol's `Mid`; on release, 0. When the replica leaves the station, `Mid` is cleared so the game's next release doesn't write to a gone material. Log, once per car: `shift view on the car in CarWashStation_BP_2: dirt shown` (or `the car has no wash material to show it on`). The old `ExtraAction` / `ShineMaterial` log hooks are gone.

Hypotheses: `GetMaterial(0)` on `CarWashMesh` is the dynamic material on the replica too once it is washable (the spray works there, so most likely); one `ApplyBrushWashes` point per grid cell covers that cell, so the host's car is not cleaned much more or less than the client's share.

Fourth two-player test (2026-12-08 22:04): the client's shift view worked (`shift view on the car in CarWashStation_BP_2: dirt shown`), but progress still did not cross. The client's pump sat at 0 until the host changed it (the join snapshot arrived before the client's car wash sync started, and the host only sent on change), and no progress was ever sent.

### Implemented: wash progress read the way the game reads it (fourth pass)

Read from the shipping exe (build 22000268), and it overturns what the first passes assumed:
- **`GetWashProgress` is the dirt left**, not a clean share: the average red of the low-res dirt render target, in an unreflected float right after `MainMaterialIndex` (0x2E8). The dirt at the start sits in the next float (0x2EC). The car is washed when dirt over start falls to `CarWashPercentTarget`.
- **`CalculateWashProgress`** reads the low-res target back synchronously (`ReadPixels`), stores the dirt, and broadcasts `OnReachedWashTarget` once the target is reached. Once the start is known it returns early unless the world's first `CarWashStation` has a car and this machine's first local player holds a `CarWashPistol`. `StartWashing` (from `PutInCar`) runs it every `WashProgressCheckSecondsInterval` and once after 0.1 s to take the start.
- **Only `Tick` captures** the low-res dirt map (every 3 s, only while the local player holds a pistol). `ApplyBrushWashes` paints the wash target and measures nothing. So a car painted from another player's washing never shows new progress on its own.
- **The render targets are shared** by every car (assets on `UWashRenderTargetData`), so only one car per machine can be washed at a time without the readings mixing.

What the mod does now:
- `core::wash_percent(dirt, start, target)`: 0 at the start, 100 once dirt over start reaches the target, 99 at most short of it. `CarWashCar.progress`, `CarWashProgress` and the client's clean ask all use it.
- `measure_wash`: `CaptureScene` on `LowResDirtMapCaptureComponent`, then `CalculateWashProgress` with the start set to 0 for the call and put back after, which skips the pistol check and the finish. The host measures after painting a client's share; a client measures after painting the host's share. A measure reads a render target back and stalls the game thread, so `core::WashMeasure` decides the rest: a car is measured only when strokes were drawn on it since its last measure (another player's that arrived, or on a client its own player's spray seen by the brush hook), every 2 s, and every 1 s once it is 80% clean so the finish isn't late. A pistol that is held but not spraying measures nothing. Without the brush hook a client counts holding the pistol as spraying.
- The host sends its pump pressure again every 5 s.
- Logs: the client logs every 5 points of its own reading (`host car N here: P% (D of its dirt left, target T), host H%, pistol in hand; sent to the host`); the host logs every bay step (`sent CarWashStation_BP_2: car N, hand wash, P%`) and every client report (`player P washed car N to Q%; painted it here from R% (K points)` or `nothing to paint`).

Not synced yet: the other player's pistol and spray as seen by anyone, the exact strokes of a wash (only the share), and the pistol in another player's hands.

### Implemented: the spray's strokes and the car's colour (fifth pass)

The fourth pass got progress across, but the clean patches didn't match: the grid painted a different part of the car than the player sprayed. Read from the exe:
- **The spray never goes through a UFunction.** `ACarWashPistol::Tick` calls `WashLineTrace` natively, which traces `NumberOfTraces` rays from the camera (spread by the nozzle's `TraceOffset`), turns hits into UVs with `FindCollisionUV` and calls `AWashableCarMesh::ApplyBrushWashes(uvs)` directly (body at image offset 0x156a750). Point i is drawn with brush MID i, at most 10 per call.
- **Strength** is the global `CarWashParamCollection` scalar `WahingStrenght` (the game's spelling), set from `ValidNozzles[NozzleIndex]->WashingStrength`.
- **`StartWashing` sets the colour** of the washing material: `BaseColour` from `CarColor`, `BareMetal_Brightness` and `ClearCoat_amount` from `RandomCoatVal`. A replica car has its own random values, so its colour changed when it went into the wash.

What the mod does now:
- `BrushWashHook`: a PolyHook detour on `ApplyBrushWashes`, installed after checking the first 16 bytes match the shipping exe (otherwise one warning and no spray sync). It runs the original and hands the points to `CarWashShare`; calls the mod makes itself are left out.
- `core::StrokeBatch` groups calls per car and strength into one `CarWashStrokes` every 0.1 s (48 strokes at most). The receiver sets `WahingStrenght` to the sender's strength, calls `ApplyBrushWashes` with the same points, puts the strength back, and marks the car for a measure (see `measure_wash` above). The strokes add up, so `CarWashStrokes` stays reliable: a lost batch would leave dirt on one machine only.
- A car that gets strokes no longer gets the progress grid, except to finish it at 100.
- `CarWashCar` carries `CarColor` and `RandomCoatVal`; a client writes them before `PutInCar`, and on the washing material if it already exists.
- Logs: `watching ApplyBrushWashes at 0x...` at start, `sending this player's spray on car N (K strokes in the first batch)` and `player P's spray on car N: drew X of Y strokes here (strength S)`.

Hypotheses for the first two-player test:
- `PressureSinceLastSpawn` is what washing adds to and what triggers `SpawnTrash`; `CarWashUsageNotification(DeltaTime)` is the per-frame use. The car wash trace shows trash every 50 s of spray, with or without a car, but neither call is visible, so the counter itself is still unread.
- A client's pistol washes the replica once the station's `CurrentVehicle` is set, without `StartNonAutomaticWashing`.
- `FinishCarWashGame` is reached through the mesh's and the machine's delegates, and calling it on the host pays and lets `GoToCarWash_C` put the car out. **Settled for the hand wash** by the car wash trace (185.020): it comes through `ProcessEvent` and pays 150, adds popularity and puts the car out. The automatic machine's delegate is still untraced.
- Starting the automatic machine on a client changes nothing but the look and sound there.

### Implemented: the pistol in another player's hands (sixth pass, `game/maintenance/WashPistolShare`, `WashPistolParts`, `core/sync/WashPistolSync`)

Until now the other machines saw only the dirt a player's spray cleaned (`CarWashStrokes`), and the pistol stayed on its station there. Read from the shipping exe (build 22000268; image base found from the object dump's exec thunks, bodies disassembled):
- **`PrimaryAction(true)`** checks the holder and the pump, then takes the nozzle actor's `ActiveNozzleData` (`ACarWashPistolNozzle` +0x230, a `UNozzleData`): `ActionsAudioComponent` gets `SetSound(NozzleStartSound)` and `Play(0)`, `LoopAudioComponent` gets `SetSound(NozzleLoopSound)` and `Play(0)`, then `GetVFXSystem()->Activate(false)`, then it writes 1 to an unreflected byte at +0x270 (right after `TimeSinceLastDistanceCheck`) and broadcasts `OnFiringStateChanged(true)`. `PrimaryAction(false)` calls `StopFiring`.
- **`StopFiring`** plays `NozzleEndSound` on `ActionsAudioComponent`, stops `LoopAudioComponent` if it plays, writes 0 at +0x270, `GetVFXSystem()->Deactivate()`, and broadcasts `OnFiringStateChanged(false)`. No Blueprint binds `OnFiringStateChanged` (bytecode grep).
- **`VFXFireActivation(bActivate)`** is only `GetVFXSystem()` then `Activate(false)` or `Deactivate()`: the `NS_CarWash` Niagara component of the pistol's `VFXNozzle` child actor (`CarWashFlex_C`). No sound.
- **`IncrementNozzle`** wraps `NozzleIndex`, sets the nozzle actor's mesh and `ActiveNozzleData` (what `CarWashPistolNozzle:ChangeNozzle` does on its own), calls `SetWashingStrength` (the global `WahingStrenght`), `SetVFXSpread(VFXSpread)` and plays `SwitchNozzleSound`.
- **`PistolDistanceCheck`** does nothing unless `HeldByPawn` is set, so a pistol nobody holds here can be moved freely.

What the mod does now, with `WashPistol` (229, both ways, like `NozzlePose`):
- **Holder:** 20 times a second it reads each station's pistol that this machine's pawn holds (`HeldByPawn`): its world pose, the firing byte at +0x270 and `NozzleIndex`. A pickup, a spray start or stop and a nozzle change go out at once and reliable; a moved pistol goes out unreliable (still: once a second); putting it down sends `flags` 0, reliable. A client sends to the host, the host to everyone.
- **Host:** shows a client's pistol and relays it to the other clients with `sender` set, reliable when the look changed (or on a put down), unreliable for a pose.
- **Every other machine:** the station's own pistol (the `Pistol` child actor, one per station) is posed at the holder's pose through the same interpolator as the fuel nozzle, with its collision off; it stays attached to the station, so putting the saved pose back restores it. The station's hose (`FuelCable`) is made to tick while shown and is tied to the pistol's `PistolCableLocation` if it ended elsewhere (once per station, logged). A nozzle is shown with `ChangeNozzle` and `SetVFXSpread`, not `IncrementNozzle`, so this machine's washing strength isn't touched. A spray is shown as `PrimaryAction` and `StopFiring` play it (the start, loop and end sounds of the nozzle, `VFXFireActivation`), without the firing byte and without the delegate, so the pistol here never traces or washes.
- **Lock and ordering:** only the station lock's holder (`StationLocks`) is shown; sequence numbers per sender drop a late pose (`NozzleTable`). Nothing heard for 4 s, the holder leaving, or the session stopping puts the pistol back (and stops its spray). If this machine's player takes the pistol anyway, the mod stops posing it and leaves it to the game.
- **Logs** (`[GSSCoop/washpistol]`): holder `this player took the pistol of CarWashStation_BP_2; its pose and spray go to the others`, `this player put down the pistol of CarWashStation_BP_2`; viewer `player P took the pistol of CarWashStation_BP_2`, `the pistol of CarWashStation_BP_2 is back on its station`, `the hose of CarWashStation_BP_2 ended at X; tied it to the pistol` (only if it wasn't), `nothing heard about the pistol of station N for a while`, and once per station `couldn't show the nozzle K or spray of the pistol at station N`. Spray and nozzle changes per message with `ExtraLogging=maintenance`.

Hypotheses for the two-player test:
- The pistol's Tick only traces and washes while the firing byte is 1, so a shown spray cleans nothing here (the dirt still comes from `CarWashStrokes`).
- The held pistol's world pose on the holder's machine is where it shows in the holder's hand on the others, the way the fuel nozzle's is.
- The station's pistol root is movable, so `K2_SetActorLocationAndRotation` moves it while nobody holds it here.
- The loop sound is spatial on the pistol, so it is heard from the holder's place.
- The station's hose ticks on its own (nothing in the station Blueprint turns it off), so the tick switch changes nothing.

### Fixed: a finished car stayed dirty on the client

Two-player test 2026-12-12: a client washed car 167 to its target and the host finished it. The host's car looked fully clean, the client's replica stayed partly dirty. The host never sent the finish: the game puts the car out in the same frame (`FinishCarWashGame`, then through the customer's `OnFinishedTask` `GoToCarWash_C:FinishBeginTask`, then `PutOutCar`, all at 185.020 in the car wash trace), so the next bay poll only saw an empty station and the client never got `CarWashCar` with the done flag.

Read from the shipping exe (build 22000268, offsets from the preferred base 0x140000000):
- **`PutOutCar`** (0x141335FA0): `Mesh->SetSimulatePhysics(true)`, `DetachFromActor(KeepWorld)`, `CurrentVehicle = null`. Nothing visual.
- **`PutInCar`** (0x141335F10): `CurrentVehicle = car`, `Mesh->SetSimulatePhysics(false)`, `AttachToComponent(WashedCarPosition, SnapToTarget)`, then a vehicle native (0x14157F890) that shows the `WashableCarMesh` component (`SetHiddenInGame(false)`, `SetVisibility(true)`), runs the wash mesh's `StartWashing` (virtual), sets the body `Mesh` to ignore the Visibility channel and hides it, and hides every `VehiclesParts` entry's `MainMesh` with its collision off. Then `StartAutomaticWashing` or `StartNonAutomaticWashing`.
- **`FinishCarWashGame`** (0x141322B10): on `TaskSuccess`, after the pay and the task broadcast, sets `AmountOfDirt` to 0 on the wash mesh's `DynamicMaterialForWashing`. On any result it ends with a vehicle native (0x1415802A0) that undoes the swap: body `Mesh` blocks Visibility again and is shown, the parts' `MainMesh` are shown with `QueryAndPhysics` collision, the `WashableCarMesh` component is hidden in game, an unreflected virtual of the wash mesh (0x141580450, the counterpart of `StartWashing`, called with false) hides `CarWashMesh` with no collision and clears its progress timer, the body `Mesh` and `MaskFront`'s `MainMesh` get `DynamicMaterialForWashing` at `MainMaterialIndex`, and the `WashableCarMesh` component is made invisible. So the host's car looks clean because of `AmountOfDirt` 0, not the dirt texture.

The fix (no message change):
- **Host:** when a car is finished (the host's game finishing it, or a client's action 101), the bay goes out as done at 100 % on the next tick, ahead of the poll that finds the station empty, on the same reliable channel. It counts as the bay last sent, so it is never sent twice.
- **Client:** a done bay is handled when it arrives, since the empty bay may follow before the next poll. Once per car it paints the replica's whole texture clean (as before) and then does what the host's game did after the finish: `AmountOfDirt` 0, the body and parts shown, the wash mesh hidden, the washing material on the body and `MaskFront`, and the replica detached from the station. Physics stays off and `PutOutCar` is not called on the replica. Not done for a car that leaves without a finish.
- **Logs:** host `CarWashStation_BP_2: car N, hand wash, 100%, done; sent before the game takes the car out`; client `host wash station: car N, hand wash, 100%, done`, `car N painted from X% to 100% clean like the host's`, `car N left the wash finished, like the host's: dirt hidden yes, car mesh shown yes, K parts shown, wash mesh hidden yes, material set`.
- **Not seen in game yet (hypotheses):** the replica looks like the host's car once the calls are done; the wash mesh's progress timer (not reachable through reflection) keeps running on the replica, as it did before, and does nothing visible. A car that leaves without a finish (`FinishCarWashGame` with a failure also runs the swap back on the host) keeps the wash mesh on the client; not traced.

## Randomness

- `AICharacterBase:SpawnTrashByCustomer` (native): drop chance and class (`TrashDropChance`, `GetRandomTrashItemClass`, `GetRandomToiletTrashItemClass`) (hypothesis).
- `AIHumanBase_BP_C:ExecuteUbergraph_AIHumanBase_BP`: `KismetMathLibrary:RandomIntegerInRange`, `KismetMathLibrary:RandomFloatInRange` (next to the footprint logic; which branch is unknown).
- `Dirty_Feet_C:ExecuteUbergraph_Dirty_Feet`: `KismetMathLibrary:RandomIntegerInRange` (decal material, cosmetic but visible).
- `Event_Denis_C:ExecuteUbergraph_Event_Denis`: `KismetMathLibrary:RandomIntegerInRange` (spawn choice); `UDenisTask:FindWallToPaint` (native, wall pick, hypothesis).
- `DenisDecal_C:ExecuteUbergraph_DenisDecal`: `KismetMathLibrary:RandomIntegerInRange` (graffiti material). A client copy gets the host's `ArrayIndex` before BeginPlay.
- `CarWash_Trash_01_C:ExecuteUbergraph_CarWash_Trash_01`: `KismetMathLibrary:RandomIntegerInRange` (tint, cosmetic).
- `ACarWash:SpawnTrash` (native): class and spawn location (hypothesis).
- No `RandomStream` use in any maintenance class.

## Open questions / next traces

- [ ] **Trace:** customer litter and footprints. Level 2 save, station open, stand near the shop for 5 minutes with GSSTracer and parameter logging on. Unmute or whitelist `AICharacterBase:SpawnTrashByCustomer`, and watch `AICharacterBase:SpawnDirtyActorByCustomer` (argument class), `GSSGameState:GetRandomTrashItemClass`, `GSSGameState:GetTrashDropChance`, `DirtyDecal:OnOverlapBegin`, `AICharacterBase:UpdateCharacterDirtyStatus`, `AICharacterBase:CheckIsDirty`, `GSSGameState:UpdateHappyAngry` (`SourceOfRenown`). Poll `GSSGameState:GetDirtyStatus` once a second.
- [ ] **Trace:** broom. Pick the broom on the tool wheel and sweep footprints until the meter drops. Watch `PlayerCharacter_BP_C:SpawnTool`, `GSSPlayerCharacter:SpawnPlayerItem` (the broom BP class name), `InteractableDecal:SetBeingCleaned`, `00_DirtyActor_C:ReceiveDestroyed`, `StatKeeper:AddValue`, `Dirty_Widget_C:OnDirtyLevelUpdated_Event_0` (arguments). Run `scripts/dump-game.ps1 -Full` while holding it so its BP gets bytecode.
- [ ] **Trace:** trash bag on loose litter. Bag several small items on the ground. Watch `BigTrashBag:AddNewTrash`, the `BigTrashBag.OnTrashDestroyed` delegate, `00_TrashItem_C:FlyToBag`, `TrashItemBase:TimedDestroyTrash`, `00_TrashItem_C:ReceiveDestroyed`.
- [ ] **Trace:** register wear to the block point. Serve customers until the register looks dirty, with parameters on. Watch `CashShop_BP_C:DurabilityUpdate` (all 3 arguments), `CashShop_BP_C:BP_DurabilityDroppedBelowCriticVal`, what refuses to scan, then the sponge until `BP_DurabilityRoseOverCriticVal`. Then save, reload, and read `ACashShop.CurrentDurability` with CoopProbe to see whether it persists.
- [ ] **Trace:** toilet. Wait for a `TakeToilet_C` customer (or raise `ToiletPercent` with CoopProbe). Watch `TakeToilet_C:StartTask`, `TakeToilet_C:FinishBeginTask`, `AICharacterBase:SpawnDirtyActorByCustomer`, `GSSGameState:GetRandomToiletTrashItemClass`, the WC meter, `GSSGameState:UpdateHappyAngry`; then clean the toilet and note the tool.
- [ ] **Trace:** graffiti. Wait for Dennis (or set `GlobalEventSubsystem.ForceSpawnDenis`). Watch `Event_Denis_C:SpawnDenis`, `DenisTask:FindWallToPaint`, `DenisDecal_C:ReceiveBeginPlay`, `CustomizationHousePart_BP_C:AddDecal`. Then try the broom on it, then paint over it (`GlobalEventSubsystem.OnDenisDecalPaintedOver`).
- [ ] **Trace:** garbage truck. Order it on the PC with a full container. Watch `PC_GarbageDeliveryTab:TryOrderGarbageCollector`, `GoToGarbage_C:StartTask`, `TrashBin:EmptyTrash`, `GSSPlayerState:SubtractMoney` or a native spend.
- [ ] **Trace:** car wash, the rest. The hand wash, pistol and pump trash spawns are traced ("Car wash (traced)"). Still open: the automatic wash (raise the car wash building with the Host tools row until the auto lever shows, then let a customer through it, watching `CarWashStation_BP_C:AutomaticOnOff`, `CarWashStation:TurnIntoAutomaticCarWash`, `AutomaticCarWash_BP_C:StartAutomaticWashing`, `FinishCarWashGame`), and taking trash out of the pump, which needs a save with the sewer open (`CarWash:OnTrashRemovedFromPump`, `CarWashTrashVolume:OnOverlapEnd`, the low-pressure and pressure-good notices). The original steps:
  Single player, level with the car wash open and the pump clean. GSSTracer with `[Params] Functions` = `CarWashStation:PutInCar, CarWashStation:PutOutCar, CarWashStation:FinishCarWashGame, CarWashStation:StartNonAutomaticWashing, CarWashStation:StartAutomaticWashing, CarWash:SetWaterPressure, CarWash:SetPressureSinceLastSpawn, CarWash:CarWashUsageNotification, CarWash:SpawnTrash, CarWash:OnTrashRemovedFromPump, CarWashTrashVolume:OnOverlapEnd, WashableCarMesh:ApplyBrushWashes, WashableCarMesh:CalculateWashProgress, CarWashPistol:PickUpByPawn, CarWashPistol:PrimaryAction, AutomaticCarWash_BP_C:StartAutomaticWashing, CarWashAutomaticParts:DidEndAutomaticWashing`. Steps: spawn a car wash customer (Host tools, "Car wash customer"), wait until it parks, pick up the pistol, wash the car clean, let it drive off; keep washing cars (or set the pressure low with `Cheat_SetCarWashWaterPressure`) until pump trash appears and the low-pressure notice shows, then pick the trash out of the pump until the pressure is good again; then switch the auto lever on and let one more customer go through the automatic wash. Poll `CarWash.CurrentWaterPressure` and `PressureSinceLastSpawn` with CoopProbe once a second if it can. Save as `research/traces/YYYY-MM-DD_car-wash.log`.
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
- Related docs: `interaction.md` (trash and bins), `customers.md` (spawns, replicas), `money.md` (popularity), `shop.md` (register), `orders.md` (paid orders)
