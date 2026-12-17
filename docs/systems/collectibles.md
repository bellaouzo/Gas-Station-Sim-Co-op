# Collectible cards (the CollectibleItems plugin)

> **Status:** syncing (placed cards: shared in the world, kept by the picker; PC card shop: a client's buy goes through the host; untested in game).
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

- **Every machine** finds the placed cards (`CollectibleCard` actors loaded with the level) every 5 s, and once a second reads its own manager's `RemovedCards` (each soft path read as one object path, asset path and sub path joined by a colon). The host reads it on the next tick after its own player clicks a card. A client puts the host's list onto its world when the list changes and every 10 s, for a card whose level streamed in since.
- **Host:** its own pickups run as in the game; the poll sees them in `RemovedCards` and broadcasts `CollectiblesTaken` (every removed card, its save's included). Joiners get the list.
- **Client click:** a block on `Base_CollectibleCard_BP_C:SimpleInteraction` skips the pickup and asks the host (action 201: `str card` path, `str cardClass`). One request per card at a time; a second click while waiting does nothing.
- **Host decides:** refuses a card already in its list (`Taken`), or a path that is neither a card actor here nor a level path named like a card (`NotACard`). Otherwise it adds the card to its own `RemovedCards` (a soft path with a null weak pointer, which the engine resolves by path), destroys its copy, records the card class for that player (player records, `save.md`), broadcasts the list and accepts. A card whose level isn't loaded on the host is still accepted by its path.
- **Client after the answer:** accepted runs the card's own `SimpleInteraction` with the local character, so its popup, sound, card and `RemovedCards` entry are the game's. If the card's level has gone meanwhile, the card class is added to the collection directly (as a trunk card is). `Taken` removes the card here with a toast. No answer leaves the card to click again. `NotACard` picks it up here anyway (logged as a warning).
- **Client for every listed card:** removes its copy (also when its level streams in later) and adds the path to its own `RemovedCards`. Cards it is asking about are left until the answer.
- **Fallback:** if a client's own `RemovedCards` gains a card it never asked about (the click hook missed), it reports it with the same action afterwards.
- Always on. Logs (`[GSSCoop/items]`): client `this player clicked the collectible card CollectibleCard_BP_Child007_2; asking the host`, `the host gave this player the collectible card ...`, `the host says the collectible card ... was already taken`, `removed the collectible card ... here`; host `N collectible card(s) were picked up in this world before`, `the host picked up the collectible card ...`, `player N picked up the collectible card ...; it is gone for everyone`, `player N picked up the collectible card ...; refused: someone picked it up first`. Toasts: "Another player found a collectible card", "Another player picked up that card first".

## Card shop (the PC)

Sources: `PC_Supply_Cards_WBP`, `VIP_ITEM_COLLECTIBLES`, `PC_OrderList_Card_WBP` and `PC_OrderList_CardPosition_WBP` bytecode (exported with AssetExport); exe disassembly of build 22000268 (addresses are exe VAs). No trace covers it yet.

1. `PC_Supply_Cards_WBP_C` (a `PC_Supply_Base_WBP_C` tab) lists `GSSGameState.CollectibleItemsManager.AllCollectibleCards` entries with `bIsUnlocked`, each as a `VIP_ITEM_COLLECTIBLES_C` showing "$ {Price}" from the class default. A card the local character already owns (`CollectiblesItemsInventory.IsCardOwned`) can't be clicked.
2. A click (`OnClickedCardToBuyCollectible`) copies the class default's `CollectibleCardStruct` and calls `PC_OrderList:AddCardToShopingBasket(struct, class)` on the basket widget `PC_OrderList_Card_WBP_C`. Its rows (`PC_OrderList_CardPosition_WBP_C`) have a remove button that calls `RemoveCard` (0x1414BB400: removes the matching `OrderCards` entry, then `UpdateCardScroll` rebuilds the list).
3. The Buy button is bound to `UPC_OrderList::TryOrderProducts` (`AddDynamic` in 0x1414B0F50 and 0x1414B1DC0; nothing binds `BuyCards`). `TryOrderProducts` (0x1414D7110) orders products when `OrderBasket` (0x290) has entries, otherwise tail-jumps to `BuyCards` when `OrderCards` (0x2A0) has entries, otherwise says the list is empty. So a card buy is a ProcessEvent call to `PC_OrderList:TryOrderProducts`.
4. `BuyCards` (0x1414846E0) reads the owning pawn's `GSSPlayerState.GetMoney`, totals the basket with `GetBasketCost` (0x141495BE0: per card `total = trunc(total + Price)`; if `0 < total < DeliveryTreshold` it adds `DeliveryCost`), and if money is strictly above the total:
   - `AGSSPlayerState::AddMoney(DetailedYieldType 11 CARDS, Quantity = card count, money = -total, bTrackEconomy 1, MoneyType 0, ForcedYieldType 2)`;
   - for each `OrderCards` entry (0x98 each: `FCollectibleCardStruct` 0x90 then a 4-byte values struct) `Character.CollectiblesItemsInventory.AddCollectibleCard(struct, 1)`, plus an analytics event `collection_card_bought`;
   - empties the basket, broadcasts `OnBuyButton` (the shop tab's `RefreshCards`) and plays `BuyDeco_Cue`.
   Otherwise it shows "Insufficient funds to order the delivery." and plays `PC_OFF_SOUND`.
5. Nothing is spawned or delivered: the card goes straight into the buyer's collection, which saves with the character.

**Selling:** there is no card selling in this build. `RemoveCollectibleCard` (0x140F8D8B0) is only reached from its exec thunk and no Blueprint calls it; the inventory's Cards tab (`Collectible_Inventory_Widget`, `CardsViewer_WBP`) only views cards, and its Sell button is `InventoryComponent:SellItem` for ordinary items. Of the 38 `AddMoney` call sites in the exe, only `BuyCards` passes `CARDS`.

**CardFound** (`ACollectibleCard:CardFound`, a BlueprintNativeEvent): `Base_CollectibleCard_BP_C` implements it as the "You found a card!" popup and pickup sound only. It changes no state, so it needs no sync.

**Before co-op handled it:** a client's buy ran in its own game. It paid the shared wallet once (through `MoneyDelta`), but the host never recorded the card, so it was lost on rejoin. The products delivery hook on the same button also refused a client's card buy while a host truck was on the road.

### Implemented (action 205 `BuyCards`, `game/items/CardShop`, `core/sync/CardShopSync`)

- **Client Buy:** a block on `PC_OrderList:TryOrderProducts` acts only when `OrderBasket` is empty and `OrderCards` isn't (the products path is left to `game/shop/delivery`, which now ignores a card-only basket). It reads the card class paths, totals them like `GetBasketCost` (with that widget's `DeliveryCost` / `DeliveryTreshold`) and, if the wallet covers it, skips the game's `BuyCards` and asks the host (action 205: `list8<str cardClass>`, `i32 cost`). One order waits at a time (15 s). If the wallet doesn't cover it, the game's own refusal runs and nothing is charged. If the basket can't be read, the game buys locally (logged as a warning).
- **Host decides:** prices each class from its default object (`CollectibleCardStruct.Price`), refuses a class that isn't a `CollectibleCard` (`NotACard`), a cost below the card prices or more than $1000 above them (`WrongPrice`), or a wallet not above the cost (`NoMoney`). Otherwise it charges the shared wallet with the same `AddMoney` call as `BuyCards` (CARDS, so the economy screen counts it), records the cards for that player (player records, so they come back on rejoin), toasts and accepts. `ActionApplied` carries the order to every client.
- **Client after the answer:** accepted adds each card to its collection (`AddCollectibleCard(struct, 1)`, as `BuyCards` does), removes them from the basket with `RemoveCard` and calls `RefreshCards` on the open shop tab. Refused or unanswered orders leave the basket as it was, with a toast.
- **Host buying:** unchanged; the game charges the shared wallet itself.
- Always on. Logs (`[GSSCoop/items]`): client `this player ordered 2 collectible cards for $65 on the PC: ...; asking the host`, `the host sold this player ...`, `the host refused the order for ...: ...`, `the host didn't answer the order for ...`; host `player N bought ... on the PC for $X from the shared wallet: ...`, `player N ordered ...; refused: ...`. Toasts: "Bought a collectible card", "Another player bought 2 collectible cards", "Not enough money for those cards", "The host refused the card order", "The host didn't answer: the cards weren't bought".

## Not yet

- `OnColllectibleCardRemoved` isn't broadcast on the host for a client's pickup (no listener found in the dumps; a native one would miss it).

## Open questions / next traces

- [ ] *(hypothesis)* `LoadCollectibleCards` destroys the cards listed in `SavedCollectibleCards`, also for a sublevel that streams in later. The client removes listed cards itself either way.
- [ ] *(hypothesis)* `SaveCollectibleCards` copies `RemovedCards` as it is, so the entries the mod adds (null weak pointer) save the same as the game's. Check: a client picks up a card, the host saves and loads, the card stays gone.
- [ ] *(hypothesis)* The click reaches `SimpleInteraction` through a path the block covers (bytecode or ProcessEvent). If not, the fallback report still keeps the world in step, but both players could take the same card.
- [ ] *(hypothesis)* The Buy button reaches `PC_OrderList:TryOrderProducts` through ProcessEvent for cards as it does for products (the products traces show it as a top-level call). If not, a client's buy runs locally as before: paid once, but the card isn't in the host's record.
- [ ] *(hypothesis)* `PC_OrderList_Card_WBP` keeps the C++ defaults for `DeliveryCost` / `DeliveryTreshold` (its CDO doesn't set them; the products list uses 25 and 150). The client reads the live values, and the host allows up to $1000 above the card prices, so this only matters if the fee is larger.
- [ ] *(hypothesis)* `RemoveCard` with a byte copy of the basket entry finds and removes it, and `RefreshCards` greys out the newly owned cards.
- [ ] **Trace: card shop buy.** Solo or as host, open the PC card shop, put two cards in the basket, take one out, add another, press Buy. Put `PC_OrderList:TryOrderProducts`, `PC_OrderList:AddCardToShopingBasket`, `PC_OrderList:RemoveCard`, `CollectiblesInventoryComponent:AddCollectibleCard` and `GSSPlayerState:AddMoney` under `[Params] Functions`; save it as `research/traces/YYYY-MM-DD_card-shop-buy.log`. Answers the three questions above and confirms the `AddMoney` arguments.
- [ ] **Trace: placed card pickup.** Pick up the Slingshot on the host, then a card on a client. Put `Base_CollectibleCard_BP_C:SimpleInteraction`, `CollectiblesInventoryComponent:AddCollectibleCard` and `GSSGameInstance:SaveCollectibleCards` under `[Params] Functions`; save and load once. Answers the three questions above.

## Sources

- Headers: `CollectibleItems.hpp`, `Collectibles.hpp`, `Base_CollectibleCard_BP.hpp`, `CollectibleCard_BP_Child0*.hpp`, `GSS2.hpp` (`AGSSGameState`, `AGSSCharacterBase`, `ABackMask`, `UGSSSaveGame`, `UPC_OrderList`).
- Bytecode: `research/extracted/CollectibleItems/Blueprints/Base_CollectibleCard_BP.bp.txt`, `research/extracted/CollectibleItems/Collectibles.bp.txt`, `research/extracted/Game/Blueprints/PlayerCharacter_BP.bp.txt`.
- Defaults: `research/extracted/Game/Blueprints/GSSGameState_BP.json` (`AllCollectibleCards`), `research/extracted/CollectibleItems/Blueprints/CollectibleCard_BP_Child0*.json`.
