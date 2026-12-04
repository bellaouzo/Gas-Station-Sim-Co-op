# Network protocol (draft, milestone 1)

- **Transport:** ENet over UDP (default port 7777) or Steam networking sockets (P2P through Valve's relay, virtual port 0). A host listens on both at once by default; a client uses Steam when it joins through a Steam invite or `steam:<id>`, and ENet for an IP address. The messages are the same on both.
- **Authority:** the host is authoritative.
- **Encoding:** every packet starts with `u8 type`. All fields are little-endian.
- **Handshake checks:** in order: protocol version, game build (only when both sides know theirs), mod version, room code, map. A Hello asking for the world skips the map check but not the room code (see "World").
- **Room code:** a host with a room code (`RoomCode` in the ini) rejects every Hello whose `room` differs, with reason 8. Codes match ignoring ASCII case and leading or trailing spaces. A host without one accepts any. The host also puts its code in the Steam lobby data (`gsscoop_room`), and a client that joins through the lobby sends that; a client joining by address sends its own `RoomCode`.
- **Hosting by room code:** the host makes a public lobby instead, tagged `gsscoop_code` with a salted 64-bit FNV-1a hash of the normalized code (`core::room_code_key`), not the code itself. A client searches the lobby list worldwide for that tag and `gsscoop_proto`, joins the first match and sends the code it typed. Without the code a lister only sees the hash, though 6 characters can be brute-forced from it, so this keeps strangers out casually rather than securely. Different DLC sets never block a join; both sides raise a DLC mismatch event with the lists only one side has. A kick is a `Reject` with reason 6 followed by a disconnect, and the others get `PlayerLeft`.
- **Disconnects:** a side that leaves on purpose (stops the session, loads a map, closes the game) first sends `Goodbye` with its reason, then closes. The transport flushes it before the close, and a closing game gives Steam 250 ms to get it out. Every disconnect a side starts (leaving, closing the game, a Reject) carries ENet disconnect data 1, or Steam end reason 1001. Steam end reason 1002 means a reliable send to that peer failed (its send buffer was full), so it was dropped rather than left missing a message. Anything else is a timeout or a dropped connection, so the other side can log it as a crash or lost connection.
- **Host leaving:** a client ends its session on the host's `Goodbye`, on a close, on a timeout, or (over Steam) when the host leaves the lobby the client joined through. A client stays in that lobby while it plays, and the host leaving it (`LobbyChatUpdate` with the host's Steam ID marked left, disconnected, kicked or banned) is often the first sign of a crashed or closed game. The client then leaves the lobby and goes back to the main menu.
- **Timeouts:** a client gives up connecting after 5 s over ENet or 15 s over Steam, and gives up on the handshake if no `Welcome` or `Reject` arrives 5 s after that. A connected peer that stops acknowledging is dropped after 5 to 10 s over ENet and 10 s over Steam (set on every Steam socket, `TimeoutConnected`). The host drops a connection that sends no `Hello` within 5 s, and a save transfer whose `WorldAck` hasn't moved for 20 s. An ENet host allows one connection over the player limit, so a full session can still answer with `Reject` reason 3. ENet packets are capped at 256 KiB, well above the largest message (a 60 KB world chunk).

| Type | Name | Dir | Channel | Fields |
|---|---|---|---|---|
| 1 | Hello | C→H | reliable | `u16 protocolVersion`, `str name`, `str mapName`, `str modVersion`, `u32 gameBuild` (0 = unknown), `u8 nDlcs` (≤ 64), `nDlcs × u32 dlcId` (strictly ascending), `u8 purpose` (0 = play, 1 = only fetch the host's save), `str room` (empty if none). A Hello with any other protocol version is read for its version only, whatever follows, so the host can still reject it |
| 2 | Welcome | H→C | reliable | `u8 yourId`, `u8 count`, then `count × {u8 id, str name}` for existing players, then the host's `str modVersion`, `u32 gameBuild`, `u8 nDlcs` (≤ 64), `nDlcs × u32 dlcId` (strictly ascending) |
| 3 | Reject | H→C | reliable | `u8 reason` (1 = version, 2 = map mismatch, 3 = full, 4 = game build, 5 = mod version, 6 = kicked, 7 = the host has no save to send, 8 = wrong room code), `str message` |
| 4 | PlayerJoined | H→all | reliable | `u8 id`, `str name` |
| 5 | PlayerLeft | H→all | reliable | `u8 id` |
| 6 | Goodbye | any | reliable | `u8 reason` (1 = stopped the session, 2 = left the world: main menu or another save, 3 = closed the game). Sent right before a deliberate close. The host sends it to every connection, a client only to the host. A host drops the client at once, as if it had disconnected |
| 10 | PlayerTransform | any | unreliable-sequenced | `u8 id`, `u32 seq`, `f64 time`, `f32×3 pos`, `f32×3 rot (P,Y,R)`, `f32×3 vel` |
| 20 | EntityBind | H→C | reliable | `u32 netId` (never 0), `u8 kind` (1 = path, 2 = placed), `str key`, `f32×3 pos` |
| 21 | EntityGone | H→C | reliable | `u32 netId` |
| 30 | MoneyState | H→C | reliable | `f32 balance` (the shared wallet; must be finite) |
| 31 | MoneyDelta | C→H | reliable | `f32 delta` (a change in the client's own wallet; must be finite) |
| 40 | TimeSync | H→C | reliable | `u32 days`, `u8 hours` (<24), `u8 minutes` (<60), `f32 timeOfDay`, `f32 skyTime`, `f32 skyInternalTime` |
| 50 | ShelfContents | H→C | reliable | `u32 shelfNetId`, `u8 count`, then `count × {str itemClass, i32 amount}` (everything on the shelf) |
| 51 | ShelfStock | H→C | reliable | `u32 shelfNetId`, `str itemClass`, `i32 amount` (≥ 0) |
| 52 | ShelfDelta | C→H | reliable | `u32 shelfNetId`, `str itemClass`, `i32 delta` (≠ 0, at most ±100000) |
| 53 | WarehouseContents | H→C | reliable | `u8 count`, then `count × {str itemClass, i32 amount}` (the whole warehouse) |
| 54 | WarehouseStock | H→C | reliable | `str itemClass`, `i32 amount` (≥ 0) |
| 55 | WarehouseDelta | C→H | reliable | `str itemClass`, `i32 delta` (≠ 0, at most ±100000) |
| 60 | LockClaim | C→H | reliable | `u32 stationNetId` (the client started using a register or pump) |
| 61 | LockRelease | C→H | reliable | `u32 stationNetId` |
| 62 | LockState | H→C | reliable | `u32 stationNetId`, `u8 holder` (0 = free) |
| 70 | ActionRequest | C→H | reliable | `u32 requestId` (≠ 0), `u16 action` (≠ 0), `u32 entityNetId` (0 = none), `blob args` |
| 71 | ActionResult | H→C | reliable | `u32 requestId`, `u8 status` (0 = accepted, 1 = denied, 2 = unknown action, 3 = bad args), `blob data` |
| 72 | ActionApplied | H→C | reliable | `u16 action` (≠ 0), `u32 entityNetId`, `u8 byPlayer`, `blob data` |
| 80 | CustomerSpawn | H→C | reliable | `u32 netId` (≠ 0), `u32 vehicleNetId` (0 = no car), `str characterClass`, `str vehicleClass` (empty exactly when there is no car), `f32×3 pos`, `f32×3 rot`, `f32×3 vehiclePos`, `f32×3 vehicleRot`, `u8 nColors`, `nColors × {str name, f32×4 rgba}`, `u8 nScalars`, `nScalars × {str name, f32 value}` (the car's paint), `u8 vehicleSetup` (the car's `VehicleOptymalizeType`, ≤ 3: 0 default, 1 fuel, 2 repair, 3 car wash; 0 without a car) |
| 81 | CustomerGone | H→C | reliable | `u32 netId` (a customer or a customer's car) |
| 82 | AiTransforms | H→C | unreliable | `u32 seq`, `f64 time`, `u8 count`, then `count × {u32 netId (≠ 0), f32×3 pos, f32×3 rot, u8 flags}` (flags: bit 0 hidden, bit 1 attached to its car, bits 2-4 the body anim Blueprint's `Vehicle`, `Ground`, `bCarEnterFinished`, bits 5-6 the pawn's `MovementType`) |
| 84 | CustomerMontage | H→C | reliable | `u32 netId` (≠ 0), `str mesh` (component name), `str montage` (object path), `f32 rate`, `f32 start` |
| 83 | CustomerAnim | H→C | reliable | `u32 netId` (≠ 0), `u8 kind` (1 = action, 2 = dialog), `i32 anim` (the game's action or dialog id) |
| 85 | CustomerTask | H→C | reliable | `u32 netId` (≠ 0), `str task` (task class name, `None` between tasks; not empty), `u32 targetNetId` (the entity the customer targets: register, pump, shelf; 0 = none or not an entity), `u8 assistant` (player serving it, 0 = none), `u8 result` (`ETaskResult`: 0 success, 1 failed, 2 ignore), `f32 fuel` (the customer's `FuelAmount`, finite, 0 to 100000) |
| 86 | CheckoutBasket | H→C | reliable | `u32 registerNetId` (≠ 0), `u32 customerNetId` (≠ 0), `u8 count`, then `count × {str itemClass (not empty), i32 amount (> 0)}` (the basket the customer put on the counter) |
| 87 | CheckoutResult | C→H | reliable | `u32 registerNetId` (≠ 0; a register or a pump), `u32 customerNetId` (≠ 0), `u8 result` (`ETaskResult`, ≤ 2), `f32 money` (finite, 0 to 100000) |
| 90 | WorldBegin | H→C | reliable | `u32 size` (1 to 64 MiB), `u32 crc32` (zlib CRC-32 of the file), `str fileName` (not empty), `str map` |
| 91 | WorldChunk | H→C | reliable | `u32 offset`, `blob data` (not empty; `offset + size` ≤ 64 MiB) |
| 92 | WorldAck | C→H | reliable | `u32 received` (bytes the client has so far, ≤ 64 MiB) |
| 100 | FieldValues | H→C | reliable | `u16 entry` (index into the field mirror table), `u32 entityNetId` (0 for a singleton entry), `u8 count`, then `count × {u8 field (index into the entry's property list), blob text (Unreal export text, UTF-8, ≤ 4096 bytes)}` |
| 101 | ForwardedCall | H→C | reliable | `u16 entry` (index into the call table), `u32 entityNetId` (the object it ran on; 0 for a singleton entry), `u8 count`, then `count × {u8 param (index among the function's parameters, return value left out), blob text (export text, ≤ 4096 bytes)}` |
| 110 | ItemSpawn | H to all | reliable | `u32 netId` (not 0), `str itemClass` (class path, not empty), `f32×3 pos`, `f32×3 rot`, `u8 owner` (0 only when resting), `u8 phase` (1 held, 2 moving, 3 resting), `u32 token` (the announcing client's number for it, 0 if the host found it), `u8 fromWorld`, `f32×3 origin` (where it lay before it was picked up, when `fromWorld` is 1) |
| 111 | ItemAnnounce | C to H | reliable | `u32 token` (not 0; the client's player id in the top byte), `str itemClass` (not empty), `f32×3 pos`, `f32×3 rot`, `u8 fromWorld`, `f32×3 origin` |
| 112 | ItemUpdate | C to H | reliable | `u32 netId`, `u8 phase` (1 to 3), `f32×3 pos`, `f32×3 rot` (the client picked up, released or put down a known item) |
| 113 | ItemState | H to all | reliable | `u32 netId`, `u8 owner` (0 only when resting), `u8 phase`, `f32×3 pos`, `f32×3 rot`, `u8 refused` (1 only on the copy sent back to a player whose claim lost) |
| 114 | ItemTransforms | any | unreliable | `u8 sender` (the host sets it to the client it relays for), `u32 seq`, `f64 time`, `u8 count` (at most 40), then `count × {u32 netId (not 0), f32×3 pos, f32×3 rot}` |
| 115 | ItemGone | C to H, H to all | reliable | `u32 netId` (put on a shelf or destroyed) |
| 120 | BuildingLevel | H→C | reliable | `u32 buildingNetId` (≠ 0), `i32 level` (0 to 1000), `bool upgrade` (1 = it just rose on the host, 0 = the current level for a joiner) |
| 121 | MapUnlocked | H→C | reliable | `str map` (not empty; a name in `AGSSGameState.UnlockedMaps`), `bool live` (1 = just bought, 0 = sent to a joiner) |
| 122 | LevelState | H→C | reliable | `str level` (not empty; the sublevel's short package name), `bool loaded`, `bool visible` (only when loaded) |

- **Strings:** `u8 length` followed by UTF-8 bytes (max 255). Lists with a `u8` count hold at most 255 entries. A sender that has to cut a string or list logs it once per message type.
- **Blobs:** `u16 length` followed by raw bytes (max 65535).
- **Other fields:** `i32` is sent as its `u32` bit pattern, enums as their underlying `u8`, and a `bool` as a `u8` that must be 0 or 1. Nested structs are their fields in order, with nothing between them.
- **Transform relay:** clients send their own `PlayerTransform` at 20 Hz, and the host relays it to the other clients.
- **Interpolation:** receivers buffer 100 ms and interpolate.
- **Protocol version:** 30. Version 2 added `EntityBind` and `EntityGone`; version 3 added `MoneyState` and `MoneyDelta`; version 4 added `TimeSync`; version 5 added `ShelfContents`, `ShelfStock` and `ShelfDelta`; version 6 added `LockClaim`, `LockRelease` and `LockState`; version 7 added `WarehouseContents`, `WarehouseStock` and `WarehouseDelta`; version 8 added `ActionRequest`, `ActionResult` and `ActionApplied`; version 9 added `CustomerSpawn` and `CustomerGone`; version 10 added `AiTransforms`; version 11 added the car paint to `CustomerSpawn`; version 12 added pose flags to `AiTransforms` and `CustomerAnim`; version 13 added `CustomerMontage` and the in-car pose flags; version 14 changed pose flag bit 1 to "attached to its car" and dropped bit 2; version 15 added the anim Blueprint's car state as bits 2-4; version 16 added the pawn's `MovementType` as bits 5-6; version 17 added `CustomerTask`; version 18 added `CheckoutBasket` and `CheckoutResult`; version 19 added the mod version, game build and DLC list to `Hello` and `Welcome`, and the game build, mod version and kicked reject reasons; version 20 added the `Hello` purpose, `WorldBegin`, `WorldChunk`, `WorldAck` and reject reason 7; version 21 added the car's setup to `CustomerSpawn`; version 22 added the fuel a customer wants to `CustomerTask`; version 23 added the room code to `Hello` and reject reason 8; version 24 added `FieldValues` and `ForwardedCall`; version 25 added the popularity row (index 1) to the field mirror's table; version 26 added action 1 (Serve); version 27 added `ItemSpawn`, `ItemAnnounce`, `ItemUpdate`, `ItemState`, `ItemTransforms` and `ItemGone`; version 28 added `BuildingLevel`, `MapUnlocked`, `LevelState` and actions 10 to 12; version 29 added `Goodbye`; version 30 added action 13 (FuelPrice).
- **Station locks:** the first claim wins. A losing claim gets a `LockState` naming the holder, joining players get every held lock, and a leaving player's locks are freed.
- **Shelves:** products are named by class path (for example `/Game/Blueprints/Items/Food/Food_1.Food_1_C`). See `docs/systems/shop.md`, "Implemented: shared shelf contents".
- **Time:** the host sends `TimeSync` once per game minute (1 real second) and to each joining player. The fields are copied raw from `AGSSGameState.TimeStruct` and the sky's `Time of Day` / `Internal Time of Day`. Clients only apply it when their clock is 2 or more game minutes off. See `docs/systems/time.md`.
- **Money:** one wallet per session, owned by the host. See `docs/systems/money.md`, "Implemented: shared wallet".

## World

A client loads the host's save before it joins, so everything the save holds (building, upgrades, trash, quests, tutorial) starts out the same.
- **Fetch:** the client connects and sends `Hello` with purpose 1. The host runs the version, build, mod and room code checks but not the map check, answers `Reject` reason 3 when no player slot is free (so a full session refuses before the download), and never makes it a player (no `Welcome`, no `PlayerJoined`).
- **Which save:** the newest world save written since the host's world loaded (an autosave of it); otherwise the slot the game loaded (`GSSGameInstance:InitLoadGame`); otherwise the newest. With none, the host sends `Reject` reason 7.
- **Transfer:** the host first saves its world (normally within a frame, at most 5 s, inside the client's answer grace), then sends `WorldBegin`, then `WorldChunk`s of 60000 bytes in order. The client answers every chunk with `WorldAck`; the host keeps at most 240000 bytes unacknowledged, well under the 2 MiB Steam send buffer each socket gets. Chunks out of order, too much data or a CRC mismatch end the transfer.
- **Load:** the client closes the connection, backs up its own saves, writes the file over each of its world saves for the same level (the `_DM` in `AutoSave12_DM.sav`) so the menu's Continue loads it whichever it picks, runs Continue (from the main menu, going there first if in game), and then joins again with purpose 0.

## Actions

A generic way for a client to ask the host to do something that only the host may decide (serve a host customer, take the last item, ...). New features add an action id and a handler instead of new message types.
- **Request:** the client picks a `requestId` (never 0, unique while pending) and sends `ActionRequest`. `args` is encoded by the action itself with the usual field types.
- **Result:** the host runs the handler registered for `action` and answers the requester with `ActionResult` (same `requestId`). `data` is the action's reply. Without a handler the status is "unknown action"; a handler that fails counts as "denied".
- **Applied:** if the host accepted the action and it changed shared state, it also broadcasts `ActionApplied` to every client (the requester included), naming the player who did it.
- **Timeout:** a client gives up on a request after 10 s, or when the session ends, and treats it as timed out. A late `ActionResult` is ignored.
- **Action ids** are listed here as features add them.

| Id | Name | Entity | Args | Reply | Host does |
|---|---|---|---|---|---|
| 1 | Serve | the host customer | `u32 stationNetId` (≠ 0), `u8 serving` (1 = the client's checkout or fill of it started, 0 = it stopped without a result) | none | Start: refuses (denied) if the customer isn't at that station, the host player or an employee serves it, another client claimed it, or the client's puppet isn't spawned; else calls `TaskBase:StartAssistant` with the client's puppet. Stop: `StopAssistant` if the puppet is still the assistant. A `CheckoutResult` ends the claim without a stop, and so does the player leaving (with `StopAssistant`) |
| 10 | Upgrade | none | `str technology` (the tech tree node's asset path, under `/Game/`) | `str technology` | Refuses (denied) if the asset isn't a `BP_AdvencedTechnologyAsset_C`, its building isn't found, the node isn't exactly one level above the building, or the game's `CheckUnlockCost` says no. Else that check pays from the host's wallet and the host calls `SetActorLevel`; the new level then goes out as `BuildingLevel` |
| 11 | BuildingBought | the building | `i32 level` (1 to 1000) | `i32 level` | The client's own game raised a building (a PC tab without a hook) and already paid through the shared wallet. Refuses if the host's building is already at that level or higher. Else `SetActorLevel` without paying |
| 12 | MapBought | none | `str map` | `str map` | The client's own game bought a sector, decoration or camper and already paid. Refuses if the host has it or no decoration camera or sublevel has that name. Else adds it to `UnlockedMaps` and loads it without paying; it then goes out as `MapUnlocked` |
| 13 | FuelPrice | none | `u8 fuelType` (0 gas station, 1 airport), `u8 reset` (1 = back to the game's default), `f32 price` (0 < price < 100; 0 and unused when `reset` is 1) | none | The client's price board pressed Set price or Reset; the client's own `ApplyPrice` / `ResetPrice` is skipped. The host puts the price on its own board of that fuel type and runs that board's `ApplyPrice` (or `ResetPrice`), so its pumps close and reopen as for a change made there. The game clamps the price to its limits, and the resulting `SetFuelSellPrice` reaches clients as a forwarded call. Refuses if the host has no board of that type |

## Building

Building levels, bought maps and their sublevels (`docs/systems/building.md`, "Implemented").
- **Levels:** the host polls `CurrentActorLevel` of every building twice a second and sends `BuildingLevel` when one rises, plus all of them to a joiner. A client applies a rise of one with `upgrade = 1` as a live upgrade, and anything else like a save load.
- **Maps:** new names in the host's `UnlockedMaps` go out as `MapUnlocked`, and a joiner gets the whole list.
- **Sublevels:** the host follows the sublevels its purchases name. For 30 s after a purchase it sends `LevelState` when one of them changes, and a joiner gets all of them. Other streaming (previews, cutscenes, promotions) is not sent.
- **Purchases:** a client's tech tree button sends action 10 and does nothing locally. Purchase screens without a hook still buy on the client, which reports the result as action 11 or 12.

## Customers

The host announces its customers so clients can show the same ones (`docs/systems/customers.md`).
- **Spawn:** when a customer's AI starts (`AI_Human_C:StartAI`), the host sends `CustomerSpawn` with fresh net ids for the customer and its car, taken from the same id space as entities. A car that is already known (a second passenger) keeps its id.
- **Gone:** when the customer or its car no longer exists on the host, it sends `CustomerGone` with that id. A customer whose car is gone keeps walking without it.
- **Join:** a joining player gets one `CustomerSpawn` per live customer. Positions are the ones at spawn time.
- **Paint:** the game gives each car a random colour at BeginPlay. `CustomerSpawn` carries every colour and scalar override of the car's paint material (`DynamicMaterial`), and the client sets them on its replica.
- **Movement:** the host sends `AiTransforms` at the player rate (20 Hz), with each tracked customer or car only when its pose moved or its flags changed, and at least once a second. A joining player gets all of them on the next send. Nothing is sent while no client is connected. Clients interpolate them 100 ms behind, like player transforms.
- **Replicas:** a client shows the host's customers and cars only while its own customer spawning is skipped (`ShareCustomers=on`), so it never shows two sets. A customer the host hides (inside a car) has the hidden flag set and is hidden on the client too.
- **Cars and montages:** a customer in a car is visible and sitting, not hidden. The game attaches a seated customer to its car; the host sets pose flag bit 1 while it is attached, and the client attaches its replica to the replica car. The body anim Blueprint's `Vehicle` / `Ground` / `bCarEnterFinished` (sitting is `Vehicle` on, `Ground` off) travel in bits 2-4 and are written on the replica every frame, together with the pawn's `MovementType` (`EMovementType`: walking, vehicle, flying), which the body animation copies from the pawn every update. The client skips the car-entry warp notifies (`ANS_CarEnterWarp`, `ANS_CarOrient`) on replicas. The host also sends every montage its customers start (`Play Montage` node or `Montage_Play`: getting in and out of the car, paying, ...) as `CustomerMontage`, and the same for montages on a customer's car (doors). `netId` names the customer or the car.
- **Tasks:** the host reads each customer's `CurrentActiveTask`, `TargetActor` and the task's `Assistant` and `TaskResult` five times a second and sends `CustomerTask` when any of them changes, plus one per customer to a joining player. Polling is used because the task functions are natives the game also calls from C++. Clients keep the latest per customer; customers targeting the same station are ordered by when they got there, which is the register queue order.
- **Remote checkout:** the host polls each register's `GetCurrentUser` twice a second; when the customer it serves next changes, it sends `CheckoutBasket` with that customer's products (also to joining players). Polling covers customers that were already in line when the session started. A client showing replicas makes the replica a queued customer of its own register and runs the game's checkout. Its `Task Result` is skipped and sent as `CheckoutResult`; the host checks the customer is still at that register with nobody serving it, then pays and finishes it. Pumps use the same message without a basket: the client puts the host's customer at a pump into its own pump's queue, and the host finishes a `TakeFuel_C` task with the fuel renown reason.
- **Animations:** walking and idling follow from the replica's speed. One-off animations (paying, thanking, angry, talking) are sent as `CustomerAnim` when the host's customer animation Blueprints receive `OnStartActionAnim` / `OnStartDialogAnim`, and the client calls the same handler on its replica.

## Mirrored values and forwarded calls

Two generic messages carry game state that needs no logic of its own (`docs/systems/ADDING.md`, "Generic pieces"). Both name a row of a table compiled into the mod (`game/mirror/MirrorTables.cpp`) by its index, so a table change needs a protocol version bump. Values and arguments travel as Unreal's export text (`FProperty::ExportTextItem`, the format of the console `set` command) and are read back with `ImportText`.
- **Targets:** a singleton entry names a class and each machine finds its own live object of it (never by path: runtime names differ per machine). An entity entry uses the entity's net id.
- **FieldValues:** the host reads each switched-on entry every period (1 s for the pilot) and sends only fields whose text changed. A joining player gets every value sent so far, after the entity snapshot. The client writes a field only when its own text differs, then calls the entry's update function, if any. Values for an object that isn't there yet are kept and retried every second; the newest value per field wins.
- **ForwardedCall:** the host sends a listed function's input arguments when it is called (captured before it runs). The client builds a parameter block, imports the arguments and calls the function with `ProcessEvent`. Arguments an entry keeps at their default aren't sent. A listed call made inside another listed call isn't sent, because the client's replay of the outer one makes it. Clients never send these, so a replay can't come back to the host.
- **Bad input:** an unknown entry, an entry switched off on the client, a missing object or function, a field or argument index out of range, or text that doesn't import is logged once per entry and session, and the message (or that field) is dropped.

## Items

Shop products a player carries, drops or throws (`AGasStationProduct`; trash, tools and the pallet are not part of it). See `docs/systems/interaction.md`, "Implemented: held items".
- **Ids:** the host names every item, from the same id space as entities. Its own pickups get an id at once. A client that picks up an item without an id (just taken off a shelf or out of stock, or never touched since the save loaded) sends `ItemAnnounce` with a token of its own; the host answers with an `ItemSpawn` to everyone that carries the token, and the client binds the id to its actor.
- **Copies:** a machine that gets `ItemSpawn` for an item it has no actor for uses its own copy when `fromWorld` is set and an unbound product of the same class lies within 25 cm of `origin` (it came from the save on every machine). Otherwise it spawns the class at `pos`.
- **Phases:** held (in the owner's hands), moving (released; the owner's game simulates it until it lies still) and resting (nobody owns it). The owner reports each change with `ItemUpdate` (the host applies its own directly) and the host broadcasts `ItemState`.
- **Ownership:** one holder per item, first claim wins. A held item can't be claimed by anyone else; a moving one can (catching a throw), and then the thrower stops simulating it. Only the owner may release it, report it at rest, stream it or remove it. A losing claim gets `ItemState` with `refused` set and the claimer lets go. A client only acts on an `ItemState` naming someone else once the host has confirmed its own claim, or when `refused` is set, so a broadcast sent before its claim arrived is ignored.
- **Same item grabbed twice:** the host remembers for 5 s where each picked item lay. An `ItemAnnounce` whose origin is within 25 cm of one of the same class is a claim on that item, and the host sends the announcer an `ItemSpawn` with its token naming the actual owner.
- **Motion:** the owner sends `ItemTransforms` at the player rate (20 Hz) for its held and moving items, only when a pose changed and at least once a second. The host checks the sender owns each item, then relays them to everyone but the sender. Receivers turn off physics and collision on items another player moves and interpolate them 100 ms behind.
- **Rest:** the game has no landing call, so the owner reports resting once the pose has stayed within 0.5 cm and 1 degree for 0.75 s, or 20 s after release. Everyone puts their copy at that pose with collision on and physics off.
- **Gone:** the owner's copy disappearing (put on a shelf, destroyed) is sent as `ItemGone`; the host removes the item and tells everyone. The host also removes a resting item its own game destroyed.
- **Join:** a joining player gets one `ItemSpawn` per item, with `fromWorld` set and `origin` at its current pose.
- **Leaving:** the items a leaving player held or moved become the host's, as moving, and fall by physics on the host until they lie still.

## Entities

Later messages name world objects by `u32 netId`. The host assigns the ids, and the `EntityBind` message tells clients which local actor each id means.
- **Kind 1, path:** an actor loaded with the level (`RF_WasLoaded`). `key` is its object path, for example `/Game/DriveableCar_basic/Maps/DemoMapka.DemoMapka:PersistentLevel.FuelStation_Bp_2`. The client looks it up with `StaticFindObject`.
- **Kind 2, placed:** an actor spawned at runtime on every machine, for example a shelf the save recreates. Its object name differs per machine. `key` is its class path. The client picks the nearest unbound actor of exactly that class within 10 cm of `pos`.
- **Snapshot:** right after `Welcome`, the host sends one `EntityBind` per known entity to the new client. Later additions are broadcast.
- **Later additions:** every 2 s the host rescans the shared classes, so actors that a sublevel brings in mid-session (a building upgrade) are added and broadcast.
- **Removal:** when the host's actor is destroyed or its sublevel unloads, it sends `EntityGone`. If the sublevel loads again, its actors come back under new ids.
- **Unresolved ids:** the client retries them every 2 s, because the actor may not have loaded yet. A system that spawns its own replica can bind it directly.
- **Lifetime:** ids only live for one session. Leaving the session or changing map clears them.
