# System map

This folder has one file per game system that co-op has to replicate. Each file starts from `_TEMPLATE.md` and draws on:
- traces recorded with GSSTracer (`research/traces/`),
- UE4SS header dumps (`research/dumps/`),
- FModel.

The sync cards on the Trello roadmap point at these files. A system is "mapped" once it has classes, state, flow, hook points and an authority plan.

| System | File | Status | Trello list |
|---|---|---|---|
| Customers & AI spawning (incl. trunk loot RNG) | `customers.md` | draft | 🚗 Customers & AI |
| Fuel pumps | `fuel.md` | draft | ⛽ Fuel, Pumps & Car Services |
| Interaction & held items | `interaction.md` | draft | 🛒 Shop / 🧍 Player Presence |
| Money & economy | `money.md` | draft (income and one spend traced) | 💰 Time, Money & Economy |
| Time of day | `time.md` | draft (tick rate measured; clock driver unknown) | 💰 Time, Money & Economy |
| Shop: shelves, stock & checkout | `shop.md` | draft (stocking and checkout traced) | 🛒 Shop, Stock & Checkout |
| Save system | (todo) | n/a | 💾 Save, Load & Join-in-Progress |
| Orders & deliveries | `orders.md` | draft (product order + truck + unload traced) | 🚚 Vehicles, Deliveries & Orders |
| Building & upgrades | (todo) | n/a | 🏗️ Station Building & Upgrades |
| Employees | (todo) | n/a | 🚗 Customers & AI |
| Quests & events | (todo) | n/a | 🏆 Quests, Progression & Achievements |
| In-game UI: HUD text, pause, main menu buttons | `ui.md` | draft (static only) | Player Presence |
| Randomness audit | (todo; collects every RNG site from the files above) | n/a | 🔍 Research |

## Cross-cutting patterns found so far

- **"GameAction" classes** (`UAddMoneyGameAction`, `USpawnEventGameAction`, ...): a possible central command pattern. They may be the cleanest single place to intercept authoritative changes. Still to be confirmed with traces.
- **"Handle actor"** (`GSSCharacterBase:SetHandleActor`): the game's name for whatever the player currently holds or uses.
- **`InteractableActor:GetCurrentUser` / `GetCurrentEmployee`**: the game already models "who is using this object". Ownership locks can build on it. However, `AInteractableActor` has no plain current-user field, so it's unclear how this is stored (`interaction.md`).
- **`GSS_InteractionManager:OnHandleActorUpdated`** fires on *every* change of the held object (pickup, throw, pump nozzle). It's the single best hook for `HoldChanged`; read `AGSSCharacterBase.HandleActor` (offset 0x0520).
- **The RNG is global and unseeded (hypothesis):** `GSS2.hpp` contains no `FRandomStream`, so sharing a seed won't keep machines in step. Every random outcome (customer spawns, tasks, trunk loot) must be **decided on the host and replicated as a result**.
- **Some setters already carry "who did it":** e.g. `UTrafficManagerSubsystem:SetFuelSellPrice(FuelType, NewPrice, BroadcastUpdate, ActionInstigator)`. Changes made through the game's action system may be attributable to a player, which is useful for request/result sync.
