# Maintenance: dirt, trash, graffiti and repairs

> **Status:** syncing. Trash and dirt lying in the world ship (`game/maintenance`, message ids 150 to 153, action 40), and trash in hands goes through item sync; untested with two players. Bins, the register sponge, graffiti, wall paint and the car wash pump are mapped (static: dumps and bytecode) but not synced.
> **Sources:** dump build `research/dumps/build-22000268-full` (headers, bytecode, object dump); traces `2026-12-01_customer-visit-angry.log`, `close-station-sign.log`, `pc-order-and-delivery.log`, `register-checkout.log`, `register-checkout-params.log`, `probe-reads-shelf-trash-time.log`. Trash pickup, throws and bins are traced in `interaction.md` and not repeated here.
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
| `ACustomizationHousePart.DynamicMaterials` (0x0230) | `TArray<FWallMaterialStruct>` | Per wall side: `CurrentDurability`, `MaxDurability`, `CurrentColour`, `ColorType` | `OnTimeUpdated_Hours` (wear, hypothesis), painting |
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
- **Garbage truck:** `PC_GarbageDeliveryTab:TryOrderGarbageCollector` (paid order, `orders.md` pattern), then the truck NPC runs `GoToGarbage_C`, which calls `TrashBin:EmptyTrash` on the container.

### Register wear and sponge (traced)

- `register-checkout-params.log` 4.865 to 15.149: one `CashShop_BP_C:DurabilityUpdate` per scanned product (8 in one checkout), each inside `CashShop:SetHoldingItem` (N). Wear is per scan.
- `register-checkout.log` 17.951: RMB in the register runs `CashShop:CameraControl` (N), then `CashShop_BP_C:OnSpongeEnabled`. From 18.084 `DurabilityUpdate` fires every frame (muted at 18.668) while the sponge scrubs (native `EnableSponge(DeltaTime)`, hypothesis). At 18.902 RMB release: `CameraControl`, `OnSpongeEnabled`.
- `CashShop_BP_C`'s ubergraph reads `BlockCashWhenReachThisDurability` (hypothesis: below it the register refuses to scan until cleaned).

### Toilet (static)

A customer whose task list has `TakeToilet_C` (chance `UAIManager.ToiletPercent`, `customers.md`) walks to a `Toilet_BP_C` stall (`IteractableActorTask:FindAndAddAsCustomer`), plays the action, and adds `EGSS_Stat::TOILET`. Toilet dirt is the `ToiletDecals` / `ToiletTrashItems` registries, filled from `ValidCustomerToiletTrashClass` and decals like `DirtyActor_Poo_C` (hypothesis).

### Graffiti (static)

`Event_Denis_C` listens to `GSSGameState.OnGameTimeUpdated` (`CalcTime`), checks `bDennisCanActivate` or `GlobalEventSubsystem.ForceSpawnDenis`, rolls `RandomIntegerInRange`, and `SpawnDenis` spawns the NPC with `AIBlueprintHelperLibrary:SpawnAIFromClass` and a `DenisPaintingWallTask`. `UDenisTask:FindWallToPaint` picks a wall. `DenisDecal_C:ReceiveBeginPlay` picks a material (random, streamer-safe variant) and the wall records it (`CustomizationHousePart_BP_C:AddDecal`). Removal: painting over fires `GlobalEventSubsystem.OnDenisDecalPaintedOver(ParentWall)`; whether the broom also works is open.

### Car wash trash (static)

Pressure drops while washing (`PressureLossPerSecond`). `ACarWash:SpawnTrash` drops a `TrashItemsToSpawn` class at an `ACarWashTrashSpawnLocation` (hypothesis: once `PressureSinceLastSpawn` passes a threshold). Trash inside `ACarWashTrashVolume` lowers pressure; removing it fires `CarWash:OnTrashRemovedFromPump`, and `OnCarWashPressureGoodAgain`. The probe trace shows 11 runtime `CarWash_Trash_01_C` items loaded from the save.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `AICharacterBase:SpawnTrashByCustomer` | n/a | Native called from `AIHumanBase_BP_C`'s ubergraph, so it can't be blocked. Replicas drop nothing (`rng.md`). **Host:** the new item is caught by the scan |
| `AICharacterBase:SpawnDirtyActorByCustomer` | n/a | Same as above. **Host:** the decal is caught by the scan and sent as `LitterSpawn` |
| `ADirtyDecal` / `ATrashItemBase` BeginPlay (`NotifyOnNewObject` on the classes) | post | **Host:** the general spawn watcher for every source (customers, `EmptyTrash`, car wash, Dennis). Assign a net id |
| `00_DirtyActor_C:ReceiveDestroyed`, `00_TrashItem_C:ReceiveDestroyed` | post | **Host:** send `DirtRemoved` / `TrashRemoved`. **Client:** a local destroy not applied by the mod is a desync; log it |
| `AICharacterBase:UpdateCharacterDirtyStatus`, `AICharacterBase:CheckIsDirty` | pre | **Client:** block (customer mood is host state) |
| `Dirty_Widget_C:OnDirtyLevelUpdated_Event_0` | post | Debug only: compare the percents on both sides after a sync |
| `GSSGameState:GetDirtyStatus` | call | Read the three percents for logs and tests |
| `InteractableDecal:SetBeingCleaned`, `TrashItemBase:SetBeingCleaned` | post | **Host:** a claim. Use it as the lock for employee targets, so a player can't sweep what an employee is cleaning |
| `TrashBin:EmptyTrash` | pre (client) / post (host) | **Client:** turn into `EmptyBinRequest`. **Host:** broadcast `BinState`; the spawned bag goes out through the spawn watcher |
| `CashShop_BP_C:DurabilityUpdate` | post | **Register user:** report `CurrentCashDurability`. **Others:** apply `RegisterDurability` |
| `Event_Denis_C:SpawnDenis`, `UDenisTask:FindWallToPaint` | pre | **Client:** block (host event) |
| `CustomizationHousePart:OnTimeUpdated_Hours` | pre (client) | **Client:** block wall wear; apply `WallPaint` |
| `CarWash:SpawnTrash`, `CarWash:SetWaterPressure` | pre (client) / post (host) | **Client:** block; apply `CarWashState`. Trash goes through the spawn watcher |
| `PC_GarbageDeliveryTab:TryOrderGarbageCollector` | pre | **Client:** send a request; host pays and spawns the truck (`orders.md`) |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Litter spawn (timer, chance, class, place) | host | Suppress `SpawnTrashByCustomer`; spawn from `ItemSpawned` |
| Dirt decal spawn (footprints, spread, toilet dirt) | host | Suppress; spawn from `DirtSpawned` |
| Meters (house, WC, shower) | derived from the synced actors | Nothing extra; recompute locally. Send `DirtLevel` only if the counts drift |
| Customer reaction to dirt (anger, leaving) | host | Suppressed with the customer AI (`customers.md`) |
| Sweeping a decal, picking or bagging trash | the cleaning player's machine claims, host confirms | Send `CleanRequest`; hide the decal locally at once; host replies with `DirtRemoved` or rejects |
| Employee cleaning | host (employees are host AI) | Show replicas only |
| Bin capacity, emptying, garbage truck | host | `interaction.md` `TrashDisposed`, plus `BinState`; truck order is a request |
| Register durability | the player using the register (lock owner) runs the minigame; host clamps and stores | Others apply `RegisterDurability` |
| Graffiti (Dennis event, wall, material) | host | Suppress the event; spawn the decal from `DirtSpawned` with the wall id |
| Wall paint wear and repaint | host | Apply `WallPaint`; painting is a request (building doc) |
| Car wash pressure and pump trash | host | Apply `CarWashState`; trash through `ItemSpawned` |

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
- **Meters:** nothing extra. The broom and WC meters count the decal and trash actors, which now match.

Hypotheses for the first two-player test:
- A trash item or decal spawned from its class at a pose looks and behaves like a dropped one (decal size comes from the class; the random footprint material may differ, which is cosmetic).
- Cleaning destroys the actor or hides it within a second; a cleaned piece that lingered hidden longer would still be reported, once it is hidden.
- The client's own cleaning employees (workers run on every machine, `rng.md`) also clean the host's trash through action 40. That is accepted until worker sync.
- A piece of trash item sync has seen and that is then bagged on a client may flash back for up to a second: item sync spawns a destroyed copy again once (`check_copies`) until the host's `ItemGone` arrives.

Not covered: bin fill (`ATrashBin.CurrentCapacity`) and emptying stay per machine, so two players can each empty the same bin and both bags are shared; the register sponge, graffiti on walls (`CustomizationHousePart.InteractableDecals`), wall paint and the car wash pump.

## Randomness

- `AICharacterBase:SpawnTrashByCustomer` (native): drop chance and class (`TrashDropChance`, `GetRandomTrashItemClass`, `GetRandomToiletTrashItemClass`) (hypothesis).
- `AIHumanBase_BP_C:ExecuteUbergraph_AIHumanBase_BP`: `KismetMathLibrary:RandomIntegerInRange`, `KismetMathLibrary:RandomFloatInRange` (next to the footprint logic; which branch is unknown).
- `Dirty_Feet_C:ExecuteUbergraph_Dirty_Feet`: `KismetMathLibrary:RandomIntegerInRange` (decal material, cosmetic but visible).
- `Event_Denis_C:ExecuteUbergraph_Event_Denis`: `KismetMathLibrary:RandomIntegerInRange` (spawn choice); `UDenisTask:FindWallToPaint` (native, wall pick, hypothesis).
- `DenisDecal_C:ExecuteUbergraph_DenisDecal`: `KismetMathLibrary:RandomIntegerInRange` (graffiti material).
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
- [ ] **Trace:** car wash pump. Wash cars until pressure is low, then clear the pump. Watch `CarWash:SpawnTrash`, `CarWash:SetWaterPressure`, `CarWashTrashVolume:OnOverlapEnd`, `CarWash:OnTrashRemovedFromPump`, `CarWash_Building_BP_C:OnPressureLow`.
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
- Mod source: `mod/GSSCoop/src/game/SyncSystems.cpp` (`TrashBin` is a shared actor class), `core/sync/CustomerTasks.cpp` (`TakeToilet_C`). No trash or dirt sync yet.
- Related docs: `interaction.md` (trash and bins), `customers.md` (spawns, replicas), `money.md` (popularity), `shop.md` (register), `orders.md` (paid orders)
