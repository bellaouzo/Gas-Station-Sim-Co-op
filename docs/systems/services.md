# Station services

> **Status:** syncing. Station painting (PC Services tab) is host-owned (action 202, untested in game). The toilet already works through customer sync. Air, water, EV charging and vending machines are not in this build.
> **Sources:** dump build 22000268 (`GSS2.hpp`, bytecode lists), the shipping exe (`GSS2-Win64-Shipping.exe`, build 22000268, addresses below are image addresses at base 0x140000000), pak exports of `PC_StationPainting_WBP`, `RepaintTruck_BP`, `Delivery_Painter` and `GoToRepaintSpot`, trace `host-station-open.log`.
> **Needed by:** the "Other station services" card.

## Summary

Services are things the station offers or buys beyond fuel, the shop and the garage. Most of them are already covered by other docs. One gap was found: a client ordering the painters on the PC paid for a truck that never came, because the order queues a vehicle that only the host spawns.

## Survey

| Service | In the game? | Who drives it | Co-op state |
|---|---|---|---|
| Toilet (`Toilet_BP_C`, task `TakeToilet_C`) | yes | Host customers. `Task Result` pays $1.50 as `SERVICES` (`host-station-open.log` at 65.404) and adds popularity (`ERenown_Reasons::TOILET`) | Works: customers run on the host and `Task Result` is blocked on replicas (`customers.md`, `money.md`). Dirt and litter sync (`maintenance.md`). The toilet unlock is a map unlock and its quests (43, 44) go through quest sync. The door opens on each machine by overlap |
| Air or water for tyres | no | | `FUEL_AIR_CLOCK_C` is the fuel minigame gauge and `Decoration_Outside_Wall_AirPump` is a decoration with no logic |
| EV charging | no | | No charger class, task or yield type in the dumps |
| Vending machines | no | | No class in the dumps. Shop machines that exist are in `machines.md` |
| Car wash | yes | | `maintenance.md` (host-owned) |
| Garage repairs and tyres | yes | | `garage.md` |
| Garbage truck (PC Services) | yes | | `GarbageOrders`, action 190 |
| Bank loans, lottery, ice cream, popcorn | yes | | `money.md`, `machines.md` |
| Racing PC, minigolf | yes | Each player locally | Fee or prize goes through the wallet watcher (`money.md`) |
| Station painting (PC Services) | yes | See below | **Was a gap, now host-owned** |

## Station painting

### Classes

| Class | Kind | Role |
|---|---|---|
| `UPC_PaintingTab` (`/Script/GSS2.PC_PaintingTab`) | native widget | `RepaintCost` (float), `TryOrderPainting()`, `OrderPainting(Vehicle, PS)` |
| `PC_StationPainting_WBP_C` | BP widget | The Services tab row. `VehicleRowName` "Painting". The Order button is bound to `TryOrderPainting` with `AddDynamic` |
| `RepaintTruck_BP_C` (`/Game/DLC001_Customization/Blueprints/RepaintService/`) | BP vehicle | `IsRepaintTruck`. Brings the painter |
| `Delivery_Painter_C`, `GoToRepaintSpot_C` | BP character, task | Walks to `RepaintServiceSpot_BP_2` (placed in `Logic_Main` of the base map) and plays the paint montage |
| `ACustomizationHousePart` | native | `RefreshPaintDurability()` sets every `DynamicMaterials` side to `MaxDurability` and destroys the wall's decals (graffiti) |

### Flow

1. `NativeConstruct`: `RepaintCost` = 500 when `GSSGameState.CentralShop.CurrentActorLevel` is 5 or less, else 100 * (level - 1) (`core::repaint_cost`).
2. Order click: `TryOrderPainting` (exec thunk through ProcessEvent). `HasEnoughMoney(RepaintCost)`, else the game's "not enough money" message. Async-loads the class from the `Painting` row, then calls `OrderPainting` (0x1414b6d40).
3. `OrderPainting`: checks the `GSSGameState` delivery status (a BP, "Delivery Status Old", looks at `AIManager.ComingVehicles` and live drivers), else a message. Then `PS->AddMoney(SERVICES, 1, -RepaintCost, true, Normal, NOT_RELEVANT)`, appends the class to `AIManager.ComingVehicles` and refreshes the PC.
4. The AI manager spawns the truck from `ComingVehicles` (host only in co-op). The painter walks to the spot, plays the montage and calls `RefreshPaintDurability` on every wall.

### Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Order and charge | host | Forward the click (action 202), never charge or queue locally |
| Truck and painter | host | See the host's truck through vehicle sync |
| Fresh walls | host | Get the walls through `WallPaint` (durability going up counts as a repaint, `maintenance.md`) |
| Graffiti removed | host | Get it through litter sync (`LitterGone`) |

### Implemented: `game/maintenance/PaintingOrders`, `core/sync/PaintingOrder`

Action 202 `OrderPainting`, client to host. Args `u8 paid` (0: the host charges, 1: the client's game already charged). No entity. Denied data `u8 reason`: 1 already queued, 2 truck already out, 3 not enough money, 4 failed. Runs with `[Sharing] ShareCustomers`, like the garbage truck.

- **Mouse click on a client:** the block hook on `TryOrderPainting` reads `RepaintCost` and the wallet. With too little money the call runs, so the game shows its own refusal and charges nothing. Otherwise the call is skipped and the host is asked with `paid = 0`.
- **Gamepad on a client:** the widget's Blueprint calls the native directly, so the block can't stop it and the client's game charges itself (that change reaches the host through `MoneyDelta`). The post hook opens a 30 s watch; once a second the client looks for its own `RepaintTruck_BP_C` in `ComingVehicles`, removes it and asks the host with `paid = 1`.
- **Host:** cost from its own station level, refuses if a truck is queued or on the road, or the wallet is short and `paid = 0`. Otherwise charges (unless paid) with the same `AddMoney` call as the game and appends the class to its `ComingVehicles`. A refused paid order is refunded with `Wallet::add`.
- **Host's own order:** unchanged, the game runs it.
- Toasts on the client: "The painters are on their way", or the refusal reason.

### Open questions

- [ ] Does a client's `ComingVehicles` ever spawn a truck? Assumed not (AI spawning is the host's), which is why the client removes its own entry.
- [ ] The client's PC tab may still show the order as available while the host's truck is out, since its delivery status reads the client's own queue. The host refuses the second order.
- [ ] The painter's montage on the client is whatever vehicle and NPC sync show; not checked.
- [ ] The refund of a refused paid order uses the host's cost. It equals the client's only while the station levels agree (they are synced).
