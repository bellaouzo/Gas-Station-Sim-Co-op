# Product and tool unlocks

> **Status:** syncing (every gate below is shared; the tool unlock row is new and not checked in game yet).
> **Sources:** game pak, exported with AssetExport: `PC_Supply_Base_WBP`, `PC_Supply_Products_WBP`, `PC_Supply_Shelves_WBP`, `PC_Supply_CarParts_WBP`, `PC_Supply_IceCreams_WBP`, `PC_Supply_Decorations_WBP`, `PC_SupplyBox`, `PC_SupplySlot`, `DT_All_Items`, `GSSGameState_BP` (`research/extracted/`); headers `research/dumps/build-22000268-full/CXXHeaderDump/GSS2.hpp` and `UHTHeaderDump/GSS2/Public/` (`PCBaseSupplyTab.h`, `SupplyStruct.h`, `SupplySlotStruct.h`); the exe (Steam build 22000268) for `GSSGameState:UnblockItem` (thunk 0x1416224D0, impl 0x1413E0120), `InteractableActor:UnlockItems` (thunk 0x141639510, impl 0x14141DC10) and `PC_Tool:CheckIsItemUnlocked` (0x141488060); trace `research/traces/2026-12-01_pc-order-and-delivery.log` (4.284 to 5.903).
> **Needed by:** "Product unlocks and licenses".

## Summary

The game has no product licenses. What a player can order on the office PC is decided by building levels, unlock tags and DLC ownership, and what the PC Tools tab sells is also gated by a small per-station list of tools the quests have opened for sale. In co-op both players must see the same products and tools for sale, and an unlock bought or earned by either player must reach the other one and any later joiner.

Findings:
- **Product categories follow building levels.** Each supply tab has a `Supply` list (`FSupplyStruct`): a building class and the level it must have, and the categories that level opens. Products and shelves: `CentralShop` (the gas station) level 1 soft drinks and snacks, 2 alcohol, tobacco and ice creams, 3 car care and newspapers (and Airstrip premium drinks), 4 hats and glasses, 5 soft toys, pastries and toys. Car parts: `Garage` levels 1 to 5. Ice creams: `IceCreamBuilding` levels 1 to 4. Decorations: `CentralShop` levels 1 to 7, plus DLC rows.
- **Products inside a category** come from `DT_All_Items`: a row shows if `bIsOrderable`, its `DlcRequired` is on, its `ItemSubCategory` matches, and its `UnlockTag` is unlocked when it has one. In the base game no row has an `UnlockTag`; only ten Junkyard DLC decorations do.
- **The old shop arrays are dead.** `AGSSGameState.FoodsShop`, `AlcoholsShop`, ... `NewsPaperShop` (`FProductShopStruct{Item, bUnLocked}`, also in `FGameStateSave`) are all `bUnLocked = false` in the class defaults, yet those products are orderable; the supply widgets never read them, and `UnblockItem` never writes them.
- **Tools have one per-station list.** `AGSSGameState.KeyItems` (0x4D0) starts as the broom, paint brush and trash bag, all locked. `UnblockItem(ItemClass)` sets the matching entry's `bUnLocked`, or appends `{ItemClass, true}`. `PC_Tool:CheckIsItemUnlocked` shows a card owned if the player's inventory has the tool, locked without its DLC, and otherwise locked while its `KeyItems` entry is false, then checks the required building level.

## Classes

| Class | Kind | Role |
|---|---|---|
| `UPCBaseSupplyTab` / `PC_Supply_Base_WBP_C` and its children (`PC_Supply_Products_WBP_C`, `_Shelves_`, `_CarParts_`, `_IceCreams_`, `_Decorations_`) | native / BP widget | A Delivery screen. `Supply` (`TArray<FSupplyStruct>`) makes one `PC_SupplyBox_C` per level (`CreateSupplyBoxes`, skips a box whose first slot's DLC is off); `CreateSlots` lists the `DT_All_Items` rows of the clicked category |
| `PC_SupplyBox_C` | BP widget | One level's box. `CheckBuidlingHasProperlevel(Level, RequiredBuilding)`: `GetInteractableBuildings`, then `GetActorLevel >= Level` sets `Building Has Required Level`; the box's slots are enabled from it. A slot with `RequiredTagToUnlock` asks `IsGameplayStuffUnlocked` (an `UnlockableGameplayStuff.*` tag) or `GetUnlockableUIState` (a UI tag) first |
| `PC_SupplySlot_C` | BP widget | One category button. `CheckIfOtherBuildingLevel` (another building's level) and `IsDLCEnabled(DlcRequired)` |
| `UActionManagerSubsystem` | native | The unlock tags (`building.md`, "Implemented: unlock tags") |
| `AGSSGameState` | native | `KeyItems` and `UnblockItem`; `Buildings` (every building whose level gates a box) |
| `UUnlockItemGameAction` (`ItemClass`) | native game action | Quest start or finish action that opens a tool for sale *(hypothesis: it calls `UnblockItem`; the tutorial's buy-the-tool steps use it, `research/extracted/TUTORIAL-SUMMARY.md`)* |
| `AInteractableActor:UnlockItems(ItemsToUnlock)` | native | A building level's `FMapIndependentBuildingSublevels.ItemsToUnlock`: calls `UnblockItem` for each |
| `UPC_Tool` / `PC_Tool_WBP_C` | native / BP widget | A Tools card; `CheckIsItemUnlocked`, `TryUnlockItem` (`key_pickup.md`) |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AInteractableActor.CurrentActorLevel` of every building in `AGSSGameState.Buildings` | int32 | Gates the supply boxes | `SetActorLevel` (tech tree, load) |
| `UActionManagerSubsystem.UnlockableGameplayStuffStates`, `UnlockableUIStates` | arrays | Gate DLC categories (`Airstrip.PremiumDrinks`, `UI.UnlockableWidgets.Buy.DuctTape`, `Upgrades.GasStation.2` for two decoration rows) and Junkyard decoration rows | quest game actions, `SetUnlockable...` |
| `AGSSGameState.KeyItems` (0x4D0), save `FGameStateSave.KeyItems` | `TArray<FProductShopStruct>` | Tools opened for sale in PC Tools | `UnblockItem`: quest actions, `UnlockItems` on a level up, `TryUnlockItem`, Quest_14/20/21 Blueprints |
| DLC ownership | per machine | Gates DLC boxes, slots and rows | never in game |

## Flow

1. Opening Delivery, then a supply tab (trace 4.284): `PC_Supply_Base_WBP_C:Construct`, `PC_SupplyBox_C:Initialize` and `CheckBuidlingHasProperlevel` per box (`InteractableActor:GetActorLevel` on `Gas_Station_1_BP`).
2. Clicking a category (5.903): `OnSupplyClicked`, `OnClickedProducts`, `CreateSlots`, a `PC_Product_ItemSlot_C` per row that passes the checks above.
3. Opening PC Tools: one `PC_Tool_WBP_C` per `DT_KeyItemsUnlockingDemoMapka` row, each running `CheckIsItemUnlocked` when built (`key_pickup.md`).

Everything is read when the screen is built, so nothing needs a redraw after a change; the next time the tab opens it shows the new state.

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Building levels | host | a client's tech tree buy goes to the host (action 10); clients copy levels (`BuildingShare`) |
| Unlock tags | host | clients copy the host's tags (`UnlockShare`) |
| Tools opened for sale (`KeyItems`) | host | clients copy the host's list (field mirror) |
| Tools owned (inventory) | the buyer, through the host | `KeyBuyShare` gives every player the tool |
| DLC | each machine | nothing; a client without the host's DLC sees fewer boxes |

## Implemented

Everything that gates products was already shared before this card; the tool list is the one piece added.

| Gate | Shared by | Joiners |
|---|---|---|
| Building levels (every supply box) | `BuildingShare` (`building.md`, "Implemented: building levels and bought maps"), `ShareBuilding` | `BuildingLevel` with every level |
| Unlock tags (DLC categories and rows) | `UnlockShare` (`building.md`, "Implemented: unlock tags"), always on | `UnlockTags` once |
| Tools bought in PC Tools | `KeyBuyShare` (`key_pickup.md`), always on | `KeyItemsBought` |
| Tools opened for sale | field mirror row **6**, below | the mirror's snapshot |

### Implemented: tool unlocks (field mirror row 6, `game/mirror/MirrorTables.cpp`)

- A field mirror row, `tool unlocks`: `GSSGameState.KeyItems`, read every 2 s on the host, sent when its export text changes and to joiners. No update function: `CheckIsItemUnlocked` reads the list each time a Tools card is built. On with `CopyHostValues` (no own switch).
- Why: a client's quests run their own `UnlockItemGameAction`s only when its quest line reaches them, so a client whose quest line is behind the host's lacks the unlock, and one that catches up across several steps may skip one *(hypothesis)*. The host's Host tools hammer calls `UnblockItem` on the host only. Then the client's Tools card for that tool stays locked while the host's is for sale. The save the joiner loads already holds the host's list; the row keeps it right during the session.
- A client's own `UnblockItem` (its quest a little ahead, a `KeyBuyShare` grant) is put back to the host's list by the mirror's recheck if the host's differs; the host makes the same call moments later, so the list settles on the host's.
- Logs (`[GSSCoop/mirror]`): host `sending tool unlocks to clients`, client `copying tool unlocks from the host`, then once `tool unlocks: applied the host's values; later ones are logged only with ExtraLogging`, or `tool unlocks: this game changed it itself; put the host's value back`. A value the client can't import logs `tool unlocks: 'KeyItems' didn't take the host's text: ...` once.

## Open questions

- *(hypothesis)* `UUnlockItemGameAction` calls `UnblockItem`; only the Blueprint quests (Quest_14, 20, 21) were seen calling it directly. The row copies the list whichever way it changes.
- *(hypothesis)* `ImportText` takes the `FProductShopStruct` array text with its soft class paths on the client (soft paths import without loading the class).
- The other shop arrays (`FoodsShop` and the rest) may still be read by some native this search didn't find. They are left alone; they never change in this build.
- DLC: a client without one of the host's DLCs never sees that DLC's boxes or rows. The handshake already exchanges DLC lists.

## In-game check

1. Host and client on a save where the trash bag, broom or paint brush is not for sale yet (early tutorial). Both open PC Tools: the card is locked on both.
2. Host plays the quest step that opens it (or uses the Host tools hammer row for the hammer). Client opens PC Tools again: the card is for sale. Client log `tool unlocks: applied the host's values`.
3. A third player joining later sees the same cards.
4. Product categories: host buys a gas station level in the tech tree; the client's Delivery tab opens the next level's box. Client log `<building> is now level N like the host's`.
</content>
</invoke>
