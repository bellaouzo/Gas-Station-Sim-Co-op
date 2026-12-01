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
| Money & economy | (todo) | n/a | 💰 Time, Money & Economy |
| Time of day | (todo) | n/a | 💰 Time, Money & Economy |
| Shop: shelves & checkout | (todo: needs a checkout trace) | n/a | 🛒 Shop, Stock & Checkout |
| Save system | (todo) | n/a | 💾 Save, Load & Join-in-Progress |
| Orders & deliveries | (todo: needs an ordering trace) | n/a | 🚚 Vehicles, Deliveries & Orders |
| Building & upgrades | (todo) | n/a | 🏗️ Station Building & Upgrades |
| Employees | (todo) | n/a | 🚗 Customers & AI |
| Quests & events | (todo) | n/a | 🏆 Quests, Progression & Achievements |
| Randomness audit | (todo; collects every RNG site from the files above) | n/a | 🔍 Research |

## Cross-cutting patterns found so far

- **"GameAction" classes** (`UAddMoneyGameAction`, `USpawnEventGameAction`, ...): a possible central command pattern. They may be the cleanest single place to intercept authoritative changes. Still to be confirmed with traces.
- **"Handle actor"** (`GSSCharacterBase:SetHandleActor`): the game's name for whatever the player currently holds or uses.
- **`InteractableActor:GetCurrentUser` / `GetCurrentEmployee`**: the game already models "who is using this object". Ownership locks can build on it.
