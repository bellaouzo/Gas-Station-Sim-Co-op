# Key items: pickups and PC Tools purchases

> **Status:** syncing (the tutorial's jerry can, lockpick and warehouse key, and every tool bought in the PC Tools tab; neither checked in game yet).
> **Sources:** bytecode of `PickUpItem_Base_C`, `PickUpItem_JerryCan_C`, `PickUpItem_PickLock_C` (game pak, `research/extracted/Game/Blueprints/Items/PickUpItems/`), `MainGame_Q_07_O_01_FindJerryCan` and `PickUpJerCanTut_C` (`research/extracted/`), object dump `research/dumps/build-22000268-full/UE4SS_ObjectDump.txt`. Purchases: `PC_Tool_WBP`, `PC_Tools`, `WBP_NewItem`, `DT_KeyItemsUnlockingDemoMapka`, `DT_All_Items`, `BigTrashBag_BP`, `PaintBrush_BP` (game pak, exported with AssetExport), `MainGame_Q_15_O_01_BuyTrashBag` and `MainGame_Q_22_O_01_BuyPainBrush` (`research/extracted/TUTORIAL-SUMMARY.md`), and the exe (Steam build 22000268) for `PC_Tool:TryUnlockItem` (impl 0x1414D8CD0, thunk 0x141679B30) and `PC_ToolsTab:CreateToolWidgets` (impl 0x14148B710).
> **Needed by:** quest 07 (`FindJerryCan`) and the later tutorial steps that use the can, the lockpick and the warehouse key; quests 15 (`BuyTrashBag`) and 22 (`BuyPainBrush`) and every later tool.

## Summary

DemoMapka has three key items lying in the level for the player to pick up once: `PickUpItem_JerryCan_2`, `PickUpItem_PickLock_3` and `PickUpItem_Key_2` (all `PickUpItem_Base_C`). Each gives a key item that lives in the player character's own `ItemInventory`, so in co-op only the player who picked it up had one, and the pickup stayed on the other machines.

## How the game does it

- `PickUpItem_Base_C:SimpleInteraction`: `CanBeInteractable`, then `GlobalEventSubsystem.OnPlayerInteraction(self)`, `GetGSSPlayerCharacter().ItemInventory.AddSoftItem(ItemClass, 1, true)`, `K2_DestroyActor()`.
- `PickUpItem_JerryCan_C:SimpleInteraction` runs the base, then `ActionManagerSubsystem:SetUnlockableUIPartState(UI.UnlockableWidgets.TabHolder, 2)` and `GetGSSHUD().GetPlayerOverlay().ShowTabHolder(true)`.
- On a save load each pickup destroys itself if the local player's `ItemInventory.FindSoftItem(item)` is true.
- `MainGame_Q_07_O_01_FindJerryCan` is an `InteractionObjective` on `PickUpItem_JerryCan_2`. The pickup tutorial (`PickUpJerCanTut_C`) is one of its finish actions (`SpawnWidgetGameAction`), not part of the pickup, so every machine shows it when its Q07 finishes (a client by the quest catch-up).

## Implemented (`KeyPickupTaken` 118, `KeyPickups` 119, `game/quests/KeyPickupShare`, `core/sync/KeyPickupSync`)

- Every machine looks for level-placed `PickUpItem_Base_C` actors every 5 s and remembers their path and `ItemClass`. Twice a second it checks them: one that went away while the local player's `FindSoftItem` is now true was picked up here.
- **Client:** sends `KeyPickupTaken` (`str pickup`, `str item`) to the host, once per pickup.
- **Host:** on its own pickup or a client's report (checked against its own pickup and item), adds it to the taken list and broadcasts `KeyPickups` (the whole list). For a client's pickup it gives its own player the item too. Joiners get the list.
- **Every machine, for each new entry:** removes its copy of the pickup and, if the local player has no such item, adds one the way `SimpleInteraction` does (`AddSoftItem(item, 1, true)`; for the jerry can also the tab holder unlock and `ShowTabHolder(true)`). `OnPlayerInteraction` isn't fired, so quests finish through the quest sync. Grants wait while the save is still loading. A player who has the item keeps it; nobody gets a second one.
- Each can is that player's own item, so its fuel stays per player (`fuel.md`).
- Always on. Logs (`[GSSCoop/quests]`): `this player picked up the JerryCan_BP_C; the host gives every player one`, host `player N picked up the JerryCan_BP_C; every player gets one`, `another player picked up the JerryCan_BP_C; this player got one too` (or `has one already`), `removed the pickup PickUpItem_JerryCan_2 here`. Toast: "Another player found the jerry can. You have one too".

## Tools bought in the PC Tools tab

### How the game does it

- The Tools tab (`PC_Tools_C : PC_ToolsTab`) makes one `PC_Tool_WBP_C : PC_Tool` card per row of `GSSWorldSettings.DTKeyItemsUnlocks` (`DT_KeyItemsUnlockingDemoMapka`: `BigTrashBag_BP`, `PaintBrush_BP`, `Broom_BP`, `Hammer_BP`, `DecalSprayingTool_BP`, `BP_VaccumGun`, DLC `BP_HandheldComputer`) whose DLC is on. The card's `ToolStruct` (`FBasketItemStruct`: name, icon, price) comes from the item's `GSSGameState.DTAllItems` row (`FItemTestStruct`: `ItemText` 0x10, `ProductClassRef` 0x58, `Icon` 0x88); `KeyItemStruct` is the unlock row (`RequiredMoney`, `LevelRequriedToUnlock`, `MailToSend`, ...).
- **Locked until a quest opens it.** `PC_Tool:CheckIsItemUnlocked` (0x141488060) also shows a card locked while its entry in `AGSSGameState.KeyItems` has `bUnLocked` false (the broom, paint brush and trash bag start that way); `GSSGameState:UnblockItem` opens it. The host's list is copied to clients by a field mirror row (`unlocks.md`).
- **Buying is `PC_Tool:TryUnlockItem`** (native, impl 0x1414D8CD0). It returns if `CheckIsItemUnlocked` says owned (the player's `ItemInventory` has it). If the wallet holds `KeyItemStruct.RequiredMoney` it calls, in order: `ItemInventory.AddSoftItem(ItemToAdd, 1, IgnoreLimit)`, the player state's money change `-RequiredMoney` (detail type 13), `GSSGameState:UnblockItem(ItemToAdd)`, `OnStateChecked(OWNED)`, `GlobalEventSubsystem.OnPlayerBought(item class, 1)`, `OnItemUnlocked(ToolStruct)`, a `PC_INTERACT` call, and the unlock row's mail if it has one (none in the base table). Short of money it shows "Not enough money." (`Error_Money0`).
- **The new item popup** is `PC_Tool_WBP_C:OnItemUnlocked`: `WidgetBlueprintLibrary:Create(self, WBP_NewItem_C)`, `SetObjectPropertyByName(SetItemIcon, Item.Icon)`, `SetTextPropertyByName(SetItemName, Item.ItemName)`, `AddToViewport(0)`. `WBP_NewItem_C:Construct` sets its text and icon, plays `ConstructAnimation`, waits 2 s past its end and removes itself.
- **The quests.** `MainGame_Q_15_O_01_BuyTrashBag_C` and `MainGame_Q_22_O_01_BuyPainBrush_C` are native `UBuyObjective`s on `OnPlayerBought`. The next objective (`OnPlayerSpawnActorObjective`, equip it) sets `UI.UnlockableWidgets.OneTimeTutorial.TrashBag` / `.PaintBrush` as a start action, so the one-time tutorial follows the quest and the unlock tags, not the purchase.
- The tool lives in that player's own `ItemInventory`. Trash bag, paint roller and broom cost 0; the hammer 575, the airbrush 1250, the vacuum 10000.

### Implemented (`KeyItemBought` 185, `KeyItemsBought` 186, `game/quests/KeyBuyShare`, `core/sync/KeyBuySync`)

- **Detect:** a post hook on `PC_Tool_WBP_C:OnItemUnlocked`, which `TryUnlockItem` calls through ProcessEvent once the purchase went through, reads `Item.ItemToAdd`. The hook is found once the PC's Tools tab has loaded; until then the hooks log says it is retrying.
- **Client:** sends `KeyItemBought` (`str item`) to the host, once per item.
- **Host:** on its own purchase or a client's report (checked: the class loads and is an `AKeyItem`), adds it to the bought list and broadcasts `KeyItemsBought` (the whole list). For a client's purchase it gives its own player the item too. Joiners get the list.
- **Every machine but the buyer, for each new item:** if the local player lacks it, `AddSoftItem(item, 1, true)` (`game/quests/KeyItemGrant`, shared with the pickups) and `GSSGameState:UnblockItem(item)`, then the game's popup: a `WBP_NewItem_C` made the same way, with the name and icon of the item's `DT_All_Items` row (or the item's own `ItemStruct` without a row), and a toast "Another player bought the Trash Bag. You have one too". A player who has it gets nothing. Grants wait while the save is loading.
- **Money and quests count once.** The grant pays nothing and fires no `OnPlayerBought`. The buyer's game pays through the shared wallet, and its `BuyObjective` counts through the quest sync (a client's `OnPlayerBought` goes to the host as an objective event); the others finish the objective by the quest catch-up.
- Always on. Logs (`[GSSCoop/quests]`): client `this player bought the BigTrashBag_BP_C; the host gives every player one`, host `player N bought the BigTrashBag_BP_C; every player gets one`, others `another player bought the BigTrashBag_BP_C; this player got one too` (or `has one already`; with `, but the new item popup didn't show` if the widget couldn't be made).

## Open questions

- *(hypothesis)* A joiner's inventory comes from the host's save, which holds every tool the host was given, so the bought list mostly finds `has one already` on a joiner. Tools bought before hosting are covered only by that save.
- *(hypothesis)* A tool card stays "buy" in a PC Tools tab that is open while another player buys it; clicking it does nothing, since `TryUnlockItem` checks the inventory first. It shows owned the next time the tab opens.
- Two players buying the same priced tool at the same moment both pay.
- The host's Unlocks row "Unlock hammer" adds the hammer without `TryUnlockItem`, so it isn't shared.

- *(hypothesis)* A joiner's character inventory comes from the host's save, so a joiner gets the items the host had when the save was written, and the pickups remove themselves. The host's list covers what was picked up during the session; a pickup taken before hosting and missing from that save isn't covered.
- *(hypothesis)* The legacy `Quest_7_FindJerryCan_C` binds the pickup's `OnDestroyed`; it isn't active in the main quest line, so removing the pickup shouldn't finish anything.
