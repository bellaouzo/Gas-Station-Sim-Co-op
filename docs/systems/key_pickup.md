# Key item pickups

> **Status:** syncing (the tutorial's jerry can, lockpick and warehouse key; not checked in game yet).
> **Sources:** bytecode of `PickUpItem_Base_C`, `PickUpItem_JerryCan_C`, `PickUpItem_PickLock_C` (game pak, `research/extracted/Game/Blueprints/Items/PickUpItems/`), `MainGame_Q_07_O_01_FindJerryCan` and `PickUpJerCanTut_C` (`research/extracted/`), object dump `research/dumps/build-22000268-full/UE4SS_ObjectDump.txt`.
> **Needed by:** quest 07 (`FindJerryCan`) and the later tutorial steps that use the can, the lockpick and the warehouse key.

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

## Open questions

- *(hypothesis)* A joiner's character inventory comes from the host's save, so a joiner gets the items the host had when the save was written, and the pickups remove themselves. The host's list covers what was picked up during the session; a pickup taken before hosting and missing from that save isn't covered.
- *(hypothesis)* The legacy `Quest_7_FindJerryCan_C` binds the pickup's `OnDestroyed`; it isn't active in the main quest line, so removing the pickup shouldn't finish anything.
