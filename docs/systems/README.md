# System map

This folder has one file per game system that co-op has to replicate. To wire a mapped system into the mod, follow `ADDING.md`.

Each file starts from `_TEMPLATE.md` and draws on:
- traces recorded with GSSTracer (`research/traces/`),
- Blueprint bytecode dumps: with `scripts/dump-game.ps1 -Full`, GSSTracer writes one file per Blueprint class listing the functions each of its functions calls and the properties it touches (`research/dumps/<build>-full/bytecode/`; Insert in game writes them on demand),
- UE4SS header dumps (`research/dumps/`),
- FModel.

The sync cards on the Trello roadmap point at these files. A doc moves through draft (being researched), mapped (classes, state, flow, hook points and an authority plan are all written), syncing (some of it is implemented) and done (everything in it syncs).

| System | File | Status | Trello list |
|---|---|---|---|
| Customers & AI spawning (incl. trunk loot RNG) | `customers.md` | syncing | Customers & AI |
| Fuel pumps | `fuel.md` | syncing | Fuel, Pumps & Car Services |
| Interaction & held items | `interaction.md` | syncing | Shop, Stock & Checkout / Player Presence |
| Player looks: each player's colour and character | `players.md` | syncing (untested in game) | Player Presence |
| Money & economy | `money.md` | syncing | Time, Money & Economy |
| Time of day | `time.md` | syncing | Time, Money & Economy |
| Desync check: state digests and resync on request | `desync.md` | syncing | Session |
| Station stats: money totals, economy totals, stat counters | `stats.md` | syncing (daily charts not yet) | Time, Money & Economy |
| Shop: shelves, stock & checkout | `shop.md` | syncing | Shop, Stock & Checkout |
| Orders & deliveries | `orders.md` | syncing | Vehicles, Deliveries & Orders |
| In-game UI: HUD text, pause, main menu buttons | `ui.md` | done | Player Presence / UX, Lobby & Steam |
| Save system | `save.md` | syncing (join loads the host's save; traced) | Save, Load & Join-in-Progress |
| Building, expansion and the tech tree | `building.md` | draft (partly traced) | Station Building & Upgrades |
| World: map layout, streaming and actor path stability | `world.md` | mapped (static: level export, dumps, bytecode and mod logs; streaming not traced); purchase sublevels, doors, levers and switches syncing | Core Sync Framework |
| Vehicles | `vehicles.md` | mapped | Vehicles, Deliveries & Orders |
| Workers | `workers.md` | mapped (static, plus the load and midnight traces; wages, shift hours and the client's copies of host workers still to trace) | Customers & AI |
| Quests, events and the tutorial | `quests.md` | mapped (static; quest lines syncing, events and challenges not yet) | Quests, Progression & Achievements |
| Key items: the tutorial's jerry can, lockpick and warehouse key, and tools bought in PC Tools (trash bag, paint roller, broom, hammer, ...) | `key_pickup.md` | syncing | Quests, Progression & Achievements |
| Collectible cards placed in the level (CollectibleItems plugin): shared in the world, kept by whoever picks one up | `collectibles.md` | syncing (untested in game; card shop not mapped) | Quests, Progression & Achievements |
| Tools: what each tool on the wheel changes, and what syncs it (airbrush stickers, vacuum gun, broom, jerry can, ...) | `tools.md` | syncing (airbrush stickers and a client's vacuum emptying a bin added, untested; broom nudge and jerry can into customer cars not yet) | Player Presence |
| Product and tool unlocks: which supply categories, products and PC Tools cards are for sale | `unlocks.md` | syncing (building levels and unlock tags already shared; tool list mirrored, unchecked in game) | Shop, Stock & Checkout |
| Random world events: sandstorm, graffiti, tourist bus | `events.md` | syncing (static: dumps and bytecode; not traced) | Quests, Progression & Achievements |
| Maintenance: cleaning, trash, graffiti, repairs | `maintenance.md` | syncing (trash and dirt in the world and in hands, bins, graffiti, wall paint; sponge mapped) | Shop, Stock & Checkout / Station Building & Upgrades |
| Car wash: pump pressure, wash stations, the pistol | `carwash.md` | syncing (pump pressure, cars in the stations, a client's washing and finish, the pistol in another player's hands; untested with two players) | Fuel, Pumps & Car Services |
| Garage: repairs and tires | `garage.md` | syncing, tested (broken parts, fixes, lift button, movement and countdown, one player per part) | Fuel, Pumps & Car Services |
| Customer satisfaction: popularity, mood faces, tips, complaints | `satisfaction.md` | mapped (popularity syncing; faces, tips and client-side changes still to do) | Customers & AI |
| Shop machines: lottery, ice cream stand, popcorn (no coffee machine, grill or fridge in this build) | `machines.md` | lottery implemented, untested; ice cream and popcorn mapped (static, not traced) | Shop, Stock & Checkout |
| Station services: toilet, PC Services painting order, and the survey of services this build lacks (air, water, EV, vending) | `services.md` | syncing (painting order implemented, untested) | Fuel, Pumps & Car Services |
| Randomness audit (collects every RNG site from the files above) | `rng.md` | mapped (open: repair replicas, traffic events, lottery) | Research & Reverse Engineering |

## Cross-cutting patterns found so far

- **"GameAction" classes** (`UAddMoneyGameAction`, `USpawnEventGameAction`, ...): a possible central command pattern. They may be the cleanest single place to intercept authoritative changes. Still to be confirmed with traces.
- **"Handle actor"** (`GSSCharacterBase:SetHandleActor`): the game's name for whatever the player currently holds or uses.
- **`InteractableActor:GetCurrentUser` / `GetCurrentEmployee`**: the game already models "who is using this object". Ownership locks can build on it. However, `AInteractableActor` has no plain current-user field, so it's unclear how this is stored (`interaction.md`).
- **`GSS_InteractionManager:OnHandleActorUpdated`** fires on *every* change of the held object (pickup, throw, pump nozzle). It's the single best hook for `HoldChanged`; read `AGSSCharacterBase.HandleActor` (offset 0x0520).
- **The RNG is global and unseeded (hypothesis):** `GSS2.hpp` contains no `FRandomStream`, so sharing a seed won't keep machines in step. Every random outcome (customer spawns, tasks, trunk loot) must be **decided on the host and replicated as a result**.
- **Some setters already carry "who did it":** e.g. `UTrafficManagerSubsystem:SetFuelSellPrice(FuelType, NewPrice, BroadcastUpdate, ActionInstigator)`. Changes made through the game's action system may be attributable to a player, which is useful for request/result sync.
