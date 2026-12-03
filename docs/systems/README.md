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
| Customers & AI spawning (incl. trunk loot RNG) | `customers.md` | draft | Customers & AI |
| Fuel pumps | `fuel.md` | draft | Fuel, Pumps & Car Services |
| Interaction & held items | `interaction.md` | draft | Shop, Stock & Checkout / Player Presence |
| Money & economy | `money.md` | draft (income and one spend traced) | Time, Money & Economy |
| Time of day | `time.md` | draft (tick rate measured; clock driver unknown) | Time, Money & Economy |
| Shop: shelves, stock & checkout | `shop.md` | draft (stocking and checkout traced) | Shop, Stock & Checkout |
| Orders & deliveries | `orders.md` | draft (product order + truck + unload traced) | Vehicles, Deliveries & Orders |
| In-game UI: HUD text, pause, main menu buttons | `ui.md` | draft (static only) | Player Presence / UX, Lobby & Steam |
| Save system | `save.md` | draft (static: dumps and bytecode; not traced) | Save, Load & Join-in-Progress |
| Building, expansion and the tech tree | `building.md` | draft (static: dumps and bytecode; not traced) | Station Building & Upgrades |
| World: map layout, streaming and actor path stability | `world.md` | draft (static: dumps and bytecode; not traced) | Core Sync Framework |
| Vehicles | `vehicles.md` | draft (static: dumps and bytecode; not traced) | Vehicles, Deliveries & Orders |
| Workers | `workers.md` | draft (static: dumps and bytecode; not traced) | Customers & AI |
| Quests, events and the tutorial | `quests.md` | draft (static: dumps and bytecode; not traced) | Quests, Progression & Achievements |
| Maintenance: cleaning, trash, graffiti, repairs | `maintenance.md` | draft (static: dumps and bytecode; not traced) | Shop, Stock & Checkout / Station Building & Upgrades |
| Randomness audit (collects every RNG site from the files above) | `rng.md` | draft (static: bytecode and headers) | Research & Reverse Engineering |

## Cross-cutting patterns found so far

- **"GameAction" classes** (`UAddMoneyGameAction`, `USpawnEventGameAction`, ...): a possible central command pattern. They may be the cleanest single place to intercept authoritative changes. Still to be confirmed with traces.
- **"Handle actor"** (`GSSCharacterBase:SetHandleActor`): the game's name for whatever the player currently holds or uses.
- **`InteractableActor:GetCurrentUser` / `GetCurrentEmployee`**: the game already models "who is using this object". Ownership locks can build on it. However, `AInteractableActor` has no plain current-user field, so it's unclear how this is stored (`interaction.md`).
- **`GSS_InteractionManager:OnHandleActorUpdated`** fires on *every* change of the held object (pickup, throw, pump nozzle). It's the single best hook for `HoldChanged`; read `AGSSCharacterBase.HandleActor` (offset 0x0520).
- **The RNG is global and unseeded (hypothesis):** `GSS2.hpp` contains no `FRandomStream`, so sharing a seed won't keep machines in step. Every random outcome (customer spawns, tasks, trunk loot) must be **decided on the host and replicated as a result**.
- **Some setters already carry "who did it":** e.g. `UTrafficManagerSubsystem:SetFuelSellPrice(FuelType, NewPrice, BroadcastUpdate, ActionInstigator)`. Changes made through the game's action system may be attributable to a player, which is useful for request/result sync.
