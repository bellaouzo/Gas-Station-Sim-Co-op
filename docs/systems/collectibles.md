# Collectible cards (the CollectibleItems plugin)

> **Status:** syncing (placed cards: shared in the world, kept by the picker; untested in game).
> **Sources:** headers `CollectibleItems.hpp`, `Collectibles.hpp`, `Base_CollectibleCard_BP.hpp`, `GSS2.hpp` (build 22000268, `research/dumps/build-22000268-full/CXXHeaderDump/`); bytecode of `Base_CollectibleCard_BP` and the `Collectibles` level (plugin pak, exported with AssetExport to `research/extracted/CollectibleItems/`), `GSSGameState_BP` defaults and `PlayerCharacter_BP` (`research/extracted/Game/Blueprints/`); object dump and actor CSV (`UE4SS_ObjectDump.txt`, `1796267164-ue4ss_actor_data.csv`). No trace yet.
> **Needed by:** the "Collectibles" card. Trunk cards are a separate path (`customers.md`, "trunk loot").

## Summary

The CollectibleItems plugin is part of the base game (no `EDLCName` entry; the cards sit in base levels). It adds collectible cards: a card is an actor lying somewhere in the map that a player clicks to put into their own card collection, and the same card classes also come from customer trunks and the PC card shop. Picking a card up gives no money, stat or achievement; it only adds the card and removes it from the world for good, which the save keeps. In co-op each player picked up their own copy and the card stayed on the other machines.

## Classes

| Class | Kind | Role |
|---|---|---|
| `ACollectible` / `ACollectibleCard` (`/Script/CollectibleItems.CollectibleCard`) | native | Card actor; `CollectibleCardStruct` (0x228, `FCollectibleCardStruct` 0x98), `StaticMeshComp`; `CollectCard`, `CardFound` |
| `Base_CollectibleCard_BP_C` (`/CollectibleItems/Blueprints/Base_CollectibleCard_BP`) | BP | Implements `Interaction`; all the pickup logic (below). `CardFoundNotification` widget |
| `CollectibleCard_BP_Child001_C` ... `Child020_C` (no 012, 015) | BP | One class per card, only defaults: the card's name, texture, `Price`, `Strength` |
| `UCollectibleItemsManager` | native component | On `AGSSGameState.CollectibleItemsManager` (0x02D0). `AllCollectibleCards`, `SpawnedCards`, `RemovedCards`; delegates `OnCollectibleCardAdded`, `OnColllectibleCardRemoved`, `OnCollectibleCardsFound`; `RandomCards` (trunk rolls) |
| `UCollectiblesInventoryComponent` | native component | A card collection: `CollectibleSlots` (`FCollectiblesSlotStruct` 0xA0: card struct, `QuantityItem` 0x98, `LastAdded` 0x9C). On `AGSSCharacterBase.CollectiblesItemsInventory` (0x0508, the player's), `ABackMask` (trunks) and `AGSSWheeledVehicle` |
| `Collectibles_C` (`/CollectibleItems/Collectibles`) | level BP | Its `ReceiveBeginPlay` only adds `'Collectibles'` to `GSSGameState.UnlockedMaps`. The level holds no actors |
| `UGSSSaveGame.SavedCollectibleCards` (0x05D8) | save field | `TArray<TSoftObjectPtr<ACollectibleCard>>`: the removed cards. `SaveCollectibleCards` / `LoadCollectibleCards` (natives on `UGSSGameInstance`) |

The placed cards (object dump, actor CSV row 371 to 375), each with the same path on every machine:

| Card | Class | Level | Position |
|---|---|---|---|
| Wild Boar | `Child002` | `/Game/Maps/Sublevels/Underground/Undergound_Chamber` | (4398, 13876, -1202) |
| Dragon | `Child005` | `/Game/DriveableCar_basic/Maps/DemoMapka` | (9058, 11552, -610) |
| Slingshot | `Child007` | `/Game/Maps/Demo_map_Environment` | (-6426, 9973, -644) |
| Magic Portal | `Child014` | `/Game/Maps/Sublevels/SandPiles` | (12551, 13892, -780) |
| Training Dummy | `Child020` | `/Game/Maps/Sublevels/Minigolf/Minigolf` | (9484, 18348, -799) |

`GSSGameState_BP`'s manager defaults list 11 other classes in `AllCollectibleCards` (001, 003, 004, 006, 009, 011, 013, 016 to 019), all unlocked: those are what `RandomCards` deals into trunks. So a placed card never comes from a trunk, and a trunk card is never placed.

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `UCollectibleItemsManager.RemovedCards` (0x0100) | `TArray<TSoftObjectPtr<ACollectibleCard>>` | Placed cards picked up in this world | A pickup; a load (from `SavedCollectibleCards`, *hypothesis*) |
| The card actor itself | actor | Lying in the level until picked up | `K2_DestroyActor` in the pickup |
| `AGSSCharacterBase.CollectiblesItemsInventory.CollectibleSlots` | per player | The player's own collection | A pickup, a trunk loot, the card shop |

## Flow

1. The player's interaction trace (`PlayerCharacter_BP_C`, bytecode offset 2962) looks for a `Collectible` hit and makes it the hit actor, so a click runs its `SimpleInteraction`.
2. `Base_CollectibleCard_BP_C:SimpleInteraction(Pawn)` (offsets 0 to 480): casts `Pawn` to `GSSCharacterBase` (fails: returns false), then `GetGSSPlayerCharacter(self).CollectiblesItemsInventory.AddCollectibleCard(self.CollectibleCardStruct, 1)` (the local player, whatever the pawn), `CardPicked()`, `Array_AddUnique(GetCollectibleItemsManager().RemovedCards, Conv_ObjectToSoftObjectReference(self))`, broadcasts `OnColllectibleCardRemoved(self.CollectibleCardStruct)`, `K2_DestroyActor()`.
3. `CardPicked` (ubergraph 110 to 645): makes a `CardNotification_C` with "You found a card!", plays `SFX_CardPickup_Cue` and removes the widget when its animation ends. `DisplayInteractionInfo` only outlines the card.
4. Saving copies `RemovedCards` to `SavedCollectibleCards` and loading destroys those cards *(hypothesis: both are natives, `SaveCollectibleCards` / `LoadCollectibleCards`)*.

No money (`AddMoney`), `StatKeeper`, achievement or quest call appears in the card's bytecode, and no Blueprint in the dumps binds the manager's delegates.

## Shared or per player: the decision

- **The card in the world is shared.** It is one object in one shared world, so when anyone picks it up it goes on every machine, like the key pickups. The host's world keeps the list (`RemovedCards`, saved with its game), so a joiner and a later session see the same world.
- **The card goes to the picker only.** The collection is per character (`AGSSCharacterBase.CollectiblesItemsInventory`), trunk cards already go only to the looter, and there are just five placed cards: giving everyone a copy would duplicate them. There is no shared progress counter to keep, and no achievement, so nothing else needs a choice.
- **Who picks it up first is the host's call.** A client's click asks the host before its game runs the pickup, so two players can't both take one card.

## Implemented (`CollectiblesTaken` 26, action 201 `TakeCollectible`, `game/items/CollectibleShare`, `core/sync/CollectibleSync`)

- **Every machine** finds the placed cards (`CollectibleCard` actors loaded with the level) every 5 s, and once a second reads its own manager's `RemovedCards` (each soft path read as one object path, asset path and sub path joined by a colon).
- **Host:** its own pickups run as in the game; the poll sees them in `RemovedCards` and broadcasts `CollectiblesTaken` (every removed card, its save's included). Joiners get the list.
- **Client click:** a block on `Base_CollectibleCard_BP_C:SimpleInteraction` skips the pickup and asks the host (action 201: `str card` path, `str cardClass`). One request per card at a time; a second click while waiting does nothing.
- **Host decides:** refuses a card already in its list (`Taken`), or a path that is neither a card actor here nor a level path named like a card (`NotACard`). Otherwise it adds the card to its own `RemovedCards` (a soft path with a null weak pointer, which the engine resolves by path), destroys its copy, records the card class for that player (player records, `save.md`), broadcasts the list and accepts. A card whose level isn't loaded on the host is still accepted by its path.
- **Client after the answer:** accepted runs the card's own `SimpleInteraction` with the local character, so its popup, sound, card and `RemovedCards` entry are the game's. If the card's level has gone meanwhile, the card class is added to the collection directly (as a trunk card is). `Taken` removes the card here with a toast. No answer leaves the card to click again. `NotACard` picks it up here anyway (logged as a warning).
- **Client for every listed card:** removes its copy (also when its level streams in later) and adds the path to its own `RemovedCards`. Cards it is asking about are left until the answer.
- **Fallback:** if a client's own `RemovedCards` gains a card it never asked about (the click hook missed), it reports it with the same action afterwards.
- Always on. Logs (`[GSSCoop/items]`): client `this player clicked the collectible card CollectibleCard_BP_Child007_2; asking the host`, `the host gave this player the collectible card ...`, `the host says the collectible card ... was already taken`, `removed the collectible card ... here`; host `N collectible card(s) were picked up in this world before`, `the host picked up the collectible card ...`, `player N picked up the collectible card ...; it is gone for everyone`, `player N picked up the collectible card ...; refused: someone picked it up first`. Toasts: "Another player found a collectible card", "Another player picked up that card first".

## Not yet

- `OnColllectibleCardRemoved` isn't broadcast on the host for a client's pickup (no listener found in the dumps; a native one would miss it).
- The card shop (`UPC_OrderList.OrderCards`, `BuyCards`) and selling cards (`EEconomyDetailedYieldType.CARDS`) aren't mapped.
- `CardFound` (native `ACollectibleCard:CardFound`, the beacon) isn't mapped; it only shows a notification.

## Open questions / next traces

- [ ] *(hypothesis)* `LoadCollectibleCards` destroys the cards listed in `SavedCollectibleCards`, also for a sublevel that streams in later. The client removes listed cards itself either way.
- [ ] *(hypothesis)* `SaveCollectibleCards` copies `RemovedCards` as it is, so the entries the mod adds (null weak pointer) save the same as the game's. Check: a client picks up a card, the host saves and loads, the card stays gone.
- [ ] *(hypothesis)* The click reaches `SimpleInteraction` through a path the block covers (bytecode or ProcessEvent). If not, the fallback report still keeps the world in step, but both players could take the same card.
- [ ] **Trace: placed card pickup.** Pick up the Slingshot on the host, then a card on a client. Put `Base_CollectibleCard_BP_C:SimpleInteraction`, `CollectiblesInventoryComponent:AddCollectibleCard` and `GSSGameInstance:SaveCollectibleCards` under `[Params] Functions`; save and load once. Answers the three questions above.

## Sources

- Headers: `CollectibleItems.hpp`, `Collectibles.hpp`, `Base_CollectibleCard_BP.hpp`, `CollectibleCard_BP_Child0*.hpp`, `GSS2.hpp` (`AGSSGameState`, `AGSSCharacterBase`, `ABackMask`, `UGSSSaveGame`, `UPC_OrderList`).
- Bytecode: `research/extracted/CollectibleItems/Blueprints/Base_CollectibleCard_BP.bp.txt`, `research/extracted/CollectibleItems/Collectibles.bp.txt`, `research/extracted/Game/Blueprints/PlayerCharacter_BP.bp.txt`.
- Defaults: `research/extracted/Game/Blueprints/GSSGameState_BP.json` (`AllCollectibleCards`), `research/extracted/CollectibleItems/Blueprints/CollectibleCard_BP_Child0*.json`.
