# Tools: what each one changes in the world

> **Status:** syncing. Every tool on the wheel is listed below with what it changes and what syncs it. Added here: airbrush stickers (`game/building/PlayerDecalShare`, messages 14 to 17, action 200) and a client's vacuum gun emptying a bin (`BinShare`, action 100); both untested with two players and static only (no trace).
> **Sources:** dump build `research/dumps/build-22000268-full` (`CXXHeaderDump/GSS2.hpp`, `GSS2_enums.hpp`, `UHTHeaderDump/GSS2/Public/GSSGameInstance.h`, `bytecode/`), pak assets the dump never loaded, exported with `tools/AssetExport` and `bp2txt.py` into `research/extracted/` (`Game/DLC001_Customization/Blueprints/Tools/`, `Game/Blueprints/KeyItems/Broom_BP`, `JerryCan_BP`, `Picklock`), `research/extracted/Game/DataTable/DT_KeyItemsUnlockingDemoMapka.json`. No trace has a tool in it yet.
> **Needed by:** "Tool effects beyond trash, dirt and wall paint".

## Summary

A tool is a key item each player's game spawns into its own hand from the tool wheel (`interaction.md`, "Tools"). Others see it through `ToolCarry`, but what it does runs only in the user's game. Most tools act on things another system already shares (litter, bins, walls, trunks, Rudy's fuel), so their effect reaches everyone through that system. Two did not: stickers sprayed with the airbrush, and a bin emptied by a client's vacuum gun shot. Both sync now.

## Every tool

The wheel is `ECircularMenuChoice` (`GSS2_enums.hpp` line 271). "Base" means the PC Tools row has `RequiredDlc` `EDLCName::BASE` (`DT_KeyItemsUnlockingDemoMapka`), even when the asset sits in a `DLC001_Customization` folder.

| Wheel choice | Tool (class) | What it changes | Synced by | Done here |
|---|---|---|---|---|
| `HAND` | none | nothing | n/a | n/a |
| `BROOM` | `Broom_BP_C : ABroom` (base, free) | Sweeps dirt decals: native, `ABroom` has no UFunctions and the Blueprint only plays the swipe montage and dust (`Broom_BP` ubergraph 182, 1290). Its `OverlapBox` gives loose trash 2 s of physics (`ActivatePhysicsOnObjectForFewSeconds(2.0)`, 2216) | Decals: litter (a destroyed decal is reported, action 40). The nudge: not synced | nothing; nudge listed under "Not yet" |
| `VACUUM_GUN` | `BP_VacuumGun_C : AVacuumGun` (base, 10000) | Fires `BP_VacuumProjectileBouncy_C` or `_Sticky_C`. The projectile's tick runs `VacuumProjectile:PullTrash` (pulls and destroys trash), `CleanTrashBin` (`TrashBin:EmptyTrash` on every bin it overlaps that isn't the container, `BP_VacuumProjectileBase` 806) and `RemoveFootPrints` (`K2_DestroyActor` on `00_DirtyActor_C`, 446). When it dies, `SpawnTrashBag` throws a `TrashItem_TrashBag_C` (327 to 645) | Trash and decals: litter. The bag: litter (`LitterAnnounce` from a client). The host's bins: `BinState`. A client's bins: **was not synced** (put back to the host's level 2 s later) | Client's emptied bin goes to the host (below) |
| `TRASH_BAG` | `BigTrashBag_BP_C : ABigTrashBag` (base, free) | Bags litter, empties small bins | litter, bins (`maintenance.md`) | nothing |
| `INVENTORY` | none | Opens the inventory; nothing in the world | n/a | n/a |
| `LOCKPICK` | `Picklock_C : APicklockBase` (tutorial pickup) | Opens a customer's trunk (`00_MaskBack_C:OpenMask`) | trunks (`customers.md`, actions 80 and 81) | nothing |
| `DECAL_SPRAYING_TOOL` | `DecalSprayingTool_BP_C : ADecalSprayingTool`, the airbrush (base, 1250) | Sprays stickers (`ADecalToPaint`) on the station, and removes them in its cleaning mode. Junkyard car painting is DLC | **was not synced** | Stickers sync (below) |
| `JERRY_CAN` | `JerryCan_BP_C : AJerryCan` (tutorial pickup) | Pours into a car's fuel cap: `InventoryComponent:AddFuel(MaxFuel)` on the cap's parent vehicle, then `SetFuel(0)` (`JerryCan_BP` ubergraph 312, 415). Filled at a pump | Rudy: `VehicleFuelDelta` (`vehicles.md`). The can's own fuel: per player. A customer's car: not synced | nothing; customer cars listed under "Not yet" |
| `HAMMER` | `Hammer_BP_C : AHammer` (base, 575) | Places and moves things, swaps walls, roof, floor, queue points, register looks | building (`building.md`) | nothing |
| `PAINTBRUSH` | `PaintBrush_BP_C : APaintBrush` (base, free) | Wall paint; painting removes the wall's graffiti | wall paint, litter (`maintenance.md`) | nothing |
| `HANDHELD_PC` | `BP_HandheldComputer_C : AHandheldComputer` (`PARTY_TIME` DLC, 2500) | Opens the PC screens anywhere | Whatever is done there goes through the PC's own systems, as on the station PC | nothing (DLC) |
| `COMMUNICATION_DEVICE`, `CANNON`, `JUNKYARD_STORAGE`, `BASE_STORAGE`, `WRENCH`, `GUEST_BOOK`, `TRAY`, `RAG`, `PLUNGER`, `DIRTY_MONEY_BAG` | `ACommunicationDevice`, `AJunkyardWrench`, `ARVGuestBook`, `ASD_Tool_Tray`, `ASD_Tool_Rag`, `ASD_Tool_Plunger` and others | DLC maps (junkyard, RV park, diner) | not synced | nothing (DLC work is deferred) |

## Airbrush stickers

### Classes

| Class | Kind | Role |
|---|---|---|
| `ADecalSprayingTool` / `DecalSprayingTool_BP_C` (`/Game/DLC001_Customization/Blueprints/Tools/DecalTool/`) | native / BP | The airbrush. `DecalSprayingState` (`EDecalSprayingState`: `PLACING`, `CLEANING`, `PAINTING`), `PreviewDecal` (0x358), `SpawnedDecal` (0x360), `DecalsArray` (the picked class), `DecalText`, `DecalColor`, `DecalAmountLimit` (0x400). Spawning is native; the Blueprint only answers the events: `PaintingDecal(SpawningDecalTransform, bIsSpawned)` spawns the spray VFX (ubergraph 1346), `OnDecalSpawn` and `OnDecalDestroy` play the spray and remove sounds (1220, 1092), `MaxDecals` shows "You've reached the sticker limit." (1780) |
| `ADecalToPaint` / `DecalToPaint_BP_C`, `Free_DecalToPaint_BP_Child_C`, `TextDecal_BP_C` | native / BP | A sticker. `bPreview` (0x258), `WallLocation`, `PlannedColor1` to `3`, `DMIDecal` (colour `Main_Color`); an `AInteractableDecal` (`DecalText`, `DecalComponent`, `DecalType` `PaintedDecal`). Its Blueprint does nothing of its own |
| `Decals_Picker_C`, `Decal_Slot_C`, `WBP_ColorSlider_C`, `WBP_SetPaintText_C` | BP widgets | Pick the class (`UptadePreviewDecalType(DecalsToPick, text, type)`), the colour (`DecalColor`, the preview's `Main_Color`) and a text sticker's words |
| `UGSSGameInstance` | native | `CreateSavedDecalData(DecalActor)` returns the sticker as the save keeps it; `LoadPlayerDecals(DecalsToLoad, bDeleteOldDecals)` spawns stickers from that and returns them (UHT `GSSGameInstance.h` lines 508 and 650, both `BlueprintCallable`) |

### State

| Where | Type | Meaning | Changes when |
|---|---|---|---|
| `ADecalToPaint` actors | actors | The stickers on the station | sprayed, removed with the cleaning mode |
| `UGSSSaveGame.SavedPlayerDecals` (0x420) | `TArray<FSavedPlayerDecals>` | Saved stickers: `SavedDefaultActor` (class, transform), `SortOrder`, `DecalText`, `DecalColor` to `DecalColor3`, `WallLocation`, `bPreview`, `bCleaned`, `SavedDecalComponentTransform` (0x100 a sticker) | `GSSGameInstance:SavePlayerDecals` |
| `AGSSGameState.PlayerDecals` (0x5E0) | `FTArrayPlayerDecals` | `AlreadyExistingPlayerDecalsNum`, `SpawnedPlayerDecalsNum`, `PlayerDecals` (actors): the station's count against `DecalAmountLimit` *(hypothesis)* | spray, remove, load |
| `UGSSSaveGame.SavedPickedDecal`, `AGSSGameState:UpdatePlayerDecal(DecalName, bIsFavourite)` | struct, call | The player's last pick, favourites and bought sticker designs | picker, `ConfirmBuy_C` |

### Implemented: airbrush stickers (`game/building/PlayerDecalShare`, `PlayerDecals`, `core/sync/PlayerDecalSync`)

`PlayerDecalSpawn` (14), `PlayerDecalGone` (15), `PlayerDecalAnnounce` (16), `PlayerDecalsSynced` (17) and action 200 (`k_action_decal_remove`). Runs with `[Sharing] ShareBuilding`, like the wall paint. Same shape as the litter sync, and it uses `core::LitterSync` for the naming, pairing and tokens.

- **What counts:** every live, shown `ADecalToPaint` found once a second, except one with `bPreview` set, any airbrush's `PreviewDecal`, and one attached to a `JunkyardCarWreck` (those are saved with the wreck).
- **The look is the save's.** The sticker's sharer reads it with `CreateSavedDecalData` (class, transform, sort order, text, three colours, wall location, cleaned flag, decal component transform) and the receiver makes it with `LoadPlayerDecals(one entry, bDeleteOldDecals=false)`, so a copy is what a save load would make. The struct layout is checked against `UGSSSaveGame.SavedPlayerDecals` when a session starts; a mismatch logs one error and turns the feature off.
- **Host:** names every sticker that has stood still for one scan and broadcasts `PlayerDecalSpawn`; one missing from a scan goes out as `PlayerDecalGone`. Joiners get one `PlayerDecalSpawn` per sticker, then `PlayerDecalsSynced`.
- **Client:** pairs each host sticker with its own of the same class within 10 cm (both loaded the same save), else makes it with `LoadPlayerDecals` (once per sticker). After `PlayerDecalsSynced`, its own unpaired stickers are destroyed: the host removed them after its last save.
- **A client's spray:** an unnamed sticker that has stood still and waited 2 s is read and sent as `PlayerDecalAnnounce` with a token. The host makes it with `LoadPlayerDecals` (so its save keeps it) and broadcasts `PlayerDecalSpawn` with the token, which the client binds to its own actor.
- **A client's removal:** a named sticker missing from the client's scan is sent as action 200; the host destroys its copy and broadcasts `PlayerDecalGone`.
- Logs (`[GSSCoop/decals]`): host `sticker N (class "text") is on the station at (x, y, z); sent to everyone`, `sticker N (...) was removed here; removing it for everyone`, `player N's sticker (...) is M now`, `player N removed sticker M (...); removed here`; client `the host's sticker N (...) made here at (...)`, `this player sprayed a sticker (...) at (...); asking the host to share it`, `the host shares this player's sticker (...) as N`, `sticker N (...) was removed here; asking the host to remove it`, `the host removed sticker N (...)`; joining `sent player N M stickers`, `synced with the host: N stickers, M of this game's own removed`.

Hypotheses for the first two-player test:
- `CreateSavedDecalData` and `LoadPlayerDecals` are plain save helpers with no other effect, and a sticker made by `LoadPlayerDecals` looks like the sprayed one (text, colour, size).
- A sticker made by `LoadPlayerDecals` counts toward `DecalAmountLimit` on that machine, and a destroyed one stops counting.
- A station sticker is not attached to the wall, so the junkyard check never skips it.
- The cleaning mode destroys or hides the sticker, rather than changing it in place.

### Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `GSSGameInstance:CreateSavedDecalData` | call | **Used:** reads a sticker for the wire |
| `GSSGameInstance:LoadPlayerDecals` | call | **Used:** makes another player's sticker |
| `DecalSprayingTool:OnDecalSpawn`, `OnDecalDestroy` | post | Not used: the scan sees both. A faster path if a second's delay shows |
| `DecalSprayingTool:SetNewDecalSprayingState` | post | Not used. Would tell placing from cleaning in the log |

## Implemented: a client's vacuum gun empties a bin (`game/maintenance/BinShare`)

No new message. `BinShare` already sent a client's own emptying as action 100 when `TrashBin:EmptyTrash` ran inside the trash bag's click or while the player held the bag (`maintenance.md`, "Implemented: trash bins"). The vacuum projectile calls `EmptyTrash` straight from its Blueprint (`BP_VacuumProjectileBase_C:CleanTrashBin`), so it was neither, and the client's empty bin was put back to the host's level 2 s later. `BinShare` now also counts `EmptyTrash` inside `BP_VacuumProjectileBase_C:CleanTrashBin` (pre and post hook, frame-scoped like the bag's click). The host empties its own bin; the bag the shot throws reaches everyone as litter. Log: `this player emptied bin N (C) with the vacuum gun here; asking the host to empty it too`, then `the host emptied bin N too`.

## Not yet

- **The broom's nudge.** A broom swept over loose trash gives it 2 s of physics on the sweeper's machine only. Litter sends a piece's first pose only, so the other machines keep it where it was.
- **The jerry can into a customer's car.** `JerryCan_BP` adds the can's fuel to the car's `ItemInventory` on the pourer's machine; on a client that is the replica. `VehicleFuelShare` takes only player vehicles (Rudy). Would need the customer car's id from `CustomerShare` and a delta like `VehicleFuelDelta`.
- **Sticker designs bought in the picker** (`ConfirmBuy_C`, `AGSSGameState:UpdatePlayerDecal`) and favourites stay per player; the price goes through the shared wallet *(hypothesis)*.
- **Junkyard car painting and stickers on wrecks** (`EDecalSprayingState::PAINTING`, `AJunkyardCarWreckCustomizable.SpawnedDecals`): DLC.
- **Every DLC tool** in the last table row, the handheld PC included, and spider webs (`ASpiderWebBase.HitsToDestroy`, a DLC003 mail).
- **What another player's tool shows while used:** the airbrush's spray VFX and sound, the vacuum's shot and projectile, play only for the user; `ToolCarry` shows the tool moving.

## Open questions / next traces

- [ ] **Two-player airbrush test** (checks "Implemented: airbrush stickers"): see the steps in the change's hand-off. Settles the hypotheses above.
- [ ] **Trace: one spray and one removal on the host** with `GSSGameInstance:CreateSavedDecalData`, `GSSGameInstance:LoadPlayerDecals`, `DecalSprayingTool:SetNewDecalSprayingState` and `DecalSprayingTool:PaintingDecal` under `[Params] Functions`. Shows whether the sticker appears at once or fades in, and what cleaning does to it.
- [ ] **Vacuum on a client next to a full small bin.** Expect the bin empty on both and one bag for everyone.

## Sources

- Headers: `research/dumps/build-22000268-full/CXXHeaderDump/GSS2.hpp` (`ABroom` line 4954, `ADecalSprayingTool` 6225, `ADecalToPaint` 6258, `FSavedPlayerDecals` 3219, `FTArrayPlayerDecals` 3908, `AGSSGameState.PlayerDecals` 6927, `AJerryCan` 8473, `AVacuumGun` 12430, `AVacuumProjectile` 12438, `ASD_Tool_*` 11690, `UGSSSaveGame.SavedPlayerDecals` 15191), `GSS2_enums.hpp` (`ECircularMenuChoice` 271, `EDecalSprayingState` 478), `UHTHeaderDump/GSS2/Public/GSSGameInstance.h` (508, 650).
- Pak Blueprints, exported to `research/extracted/Game/`: `DLC001_Customization/Blueprints/Tools/DecalTool/DecalSprayingTool_BP`, `Decals/DecalToPaint_BP`, `UI/Decals_Picker`, `Vacuum/BP_VacuumGun`, `Vacuum/BP_VacuumProjectileBase`, `_Bouncy`, `_Sticky`, `Blueprints/KeyItems/Broom_BP`, `JerryCan_BP`.
- Data table: `research/extracted/Game/DataTable/DT_KeyItemsUnlockingDemoMapka.json` (prices and `RequiredDlc`).
- Bytecode: `research/dumps/build-22000268-full/bytecode/FuelEnter_00_C.txt` (the cap's click takes the jerry can).
- Other docs: `interaction.md` (holding tools), `maintenance.md` (litter, bins, wall paint), `vehicles.md` (Rudy's fuel), `customers.md` (trunks), `building.md` (hammer).
