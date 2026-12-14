# Station services

> **Status:** syncing. Station painting (PC Services tab) is host-owned (action 202, works in game). The client's tab shows the host's painters (`DeliveryComing` bit 4, untested in game). The toilet already works through customer sync. Air, water, EV charging and vending machines are not in this build.
> **Sources:** dump build 22000268 (`GSS2.hpp`, bytecode lists), the shipping exe (`GSS2-Win64-Shipping.exe`, build 22000268, addresses below are image addresses at base 0x140000000), pak exports (`tools/AssetExport`) of `PC_StationPainting_WBP`, `WBP_ShopOrder_Animation`, `RepaintTruck_BP`, `Delivery_Painter`, `Delivery_Base`, `GoToRepaintSpot` and `00_Vehicle`, trace `host-station-open.log`.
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

### What opens it

The Services tab is `PC_Services_C`, a `PC_Selectable_Base_Tab_C` that builds one `WBP_PC_Card_C` per `CardsToCreate` entry (pak export, 2026-12-14). Each card checks its `GameplayTagUnlock` with `ActionManagerSubsystem:GetUnlockableUIState` and its building with `GetActorLevel() >= RequiredLevel`, once, when the tab is built:

| Card | Tag | Building level |
|---|---|---|
| Garbage collection | `UI.UnlockableWidgets.Tabs.Garbage` (quest 20) | none |
| Loan | `UI.UnlockableWidgets.Tabs.Loan` (quest 31) | none |
| Wall repaint (station painting) | none | gas station (`MAIN_STATION`) level 5 |

The Services button itself needs `UI.UnlockableWidgets.Tabs.Services` (`DA_PC_Services.UnlockingTag`). Quest 77 ("upgrade the gas station to level 5") unlocks `Tabs.StationPainting`, but the card reads only the level. Host tools: Unlocks, "Unlock station painting (PC Services)" sets both tags and raises the gas station to 5 (`docs/HOST-TOOLS.md`).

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

### The tab's state on a client

What the tab shows (pak export of `PC_StationPainting_WBP` and `WBP_ShopOrder_Animation`): the row holds `WBP_ShopOrder_Animation`, a `UPC_DeliveryStatus` set up with the `Painting` row (`InitializeDeliveryStatus('Painting')`, also called again after a gamepad order). Its `CheckForDeliveryStatus` asks `GSSGameState_BP_C:DeliveryStatus`, the same check `OrderPainting` refuses on, and shows "On the way to the gas station.", "Returning from the gas station." or "Waiting for an order." (`StartDeliveryAnimation`). `Delivery Status Old` counts a delivery when the class is in the local `AIManager.ComingVehicles` or a live vehicle's driver runs the row's task. A client's replica painter has no task, and the truck is only in the host's queue, so before this the client's tab said "Waiting for an order" while the host's painters were queued or out.

Now it works like the products truck and the tanker (`orders.md`, "The PC delivery status on a client"):

- **Host:** `queued_kinds` reports a `RepaintTruck_BP_C` in its `ComingVehicles` as bit 4 (`k_coming_painting`) of `DeliveryComing` (135), on change and to joiners. Log `delivery queue: products truck not queued, fuel tanker not queued, painters' truck queued`.
- **Client:** the painters count as coming while the host has them queued, and while the host's painter (a `CustomerSpawn` with `vehicle_class` `RepaintTruck_BP_C`) runs `GoToRepaintSpot_C` or has no task yet; held 3 s like the other kinds. While coming, `DeliveryStatusShow` keeps one `RepaintTruck_BP_C` in the client's own `ComingVehicles` (log `PC delivery status: showing the host's painters' truck`, then `... the host's painters' truck is no longer coming`), so the tab shows the host's state and the client's own `OrderPainting` refuses with the game's message.
- **Mouse click while shown:** the block hook lets the game's call run (log `the host's painters are on their way, as this PC shows; the game refuses this order itself`); the game refuses with its own message and charges nothing.
- **The client's own entries:** unlike the trucks, other `RepaintTruck_BP_C` entries aren't swept by `DeliveryStatusShow`, because a gamepad order's entry is how `PaintingOrders` knows the client's game paid. `PaintingOrders` only takes an entry beyond the one shown, so it never takes the status entry and never sends a paid order for money the client didn't spend.
- **Difference to the host:** the host refuses a client's order until the painters' truck has left the map (`truck_out`), while both tabs say "Waiting for an order" as soon as the painter has finished. A click then gets "The painters are already on their way".

### The painter and the truck on a client (static, 2026-12-14)

- `Delivery_Painter_C` and `Delivery_NBM_Painter_C` derive from `Delivery_Base_C`, an `AIHumanBase_BP_C`, like the products and fuel drivers. `AIManager_BP_C:SetupDeliveryCars` branches on `IsRepaintTruck` and gives the driver its task (`LoadTaskIfNeeded`, `TaskList` add). So the painter passes `AI_Human_C:StartAI` and `CustomerShare` announces it with its car: clients get a replica `RepaintTruck_BP_C` and painter, posed by `AiTransforms`, with its `CustomerTask`.
- `GoToRepaintSpot_C` plays the paint montage with the "Play Montage" node (`PlayMontageCallbackProxy:CreateProxyObjectForPlayMontage`, montage from `GetMontageToPlayBasedOnSkeleton` with tag `Animations.NPCs.Services.Repaint`), which `CustomerShare` hooks on the host and sends as `CustomerMontage`; clients load and play it on the replica.
- `RepaintTruck_BP_C` has no event graph of its own, and `00_Vehicle_C` only uses `IsRepaintTruck` in its "special vehicle" test (the objective marker branch), so the replica truck adds nothing to the client's `ComingVehicles`.
- The walls repaint through `WallPaint`, the graffiti go through `LitterGone`. Nothing else in the task changes state.
- So no extra sync is needed. *Unverified in game:* the replica painter's walk to `RepaintServiceSpot_BP_2` and the montage on a client.

### Open questions

- [ ] Does a client's `ComingVehicles` ever spawn a truck? Assumed not (AI spawning is the host's), which is why the client removes its own entry.
- [x] The client's PC tab showed the order as available while the host's truck was out. Fixed with `DeliveryComing` bit 4 and `DeliveryStatusShow` (above); untested in game.
- [ ] The painter's walk and montage on a client: statically mirrored as a host customer (above); not seen in game.
- [ ] The refund of a refused paid order uses the host's cost. It equals the client's only while the station levels agree (they are synced).
