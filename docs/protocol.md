# Network protocol (draft, milestone 1)

- **Transport:** ENet over UDP, default port 7777.
- **Authority:** the host is authoritative.
- **Encoding:** every packet starts with `u8 type`. All fields are little-endian.
- **Version check:** a `PROTOCOL_VERSION` mismatch rejects the join.

| Type | Name | Dir | Channel | Fields |
|---|---|---|---|---|
| 1 | Hello | C→H | reliable | `u16 protocolVersion`, `str name`, `str mapName` |
| 2 | Welcome | H→C | reliable | `u8 yourId`, `u8 count`, then `count × {u8 id, str name}` for existing players |
| 3 | Reject | H→C | reliable | `u8 reason` (1 = version, 2 = map mismatch, 3 = full), `str message` |
| 4 | PlayerJoined | H→all | reliable | `u8 id`, `str name` |
| 5 | PlayerLeft | H→all | reliable | `u8 id` |
| 10 | PlayerTransform | any | unreliable-sequenced | `u8 id`, `u32 seq`, `f64 time`, `f32×3 pos`, `f32×3 rot (P,Y,R)`, `f32×3 vel` |
| 20 | EntityBind | H→C | reliable | `u32 netId` (never 0), `u8 kind` (1 = path, 2 = placed), `str key`, `f32×3 pos` |
| 21 | EntityGone | H→C | reliable | `u32 netId` |
| 30 | MoneyState | H→C | reliable | `f32 balance` (the shared wallet; must be finite) |
| 31 | MoneyDelta | C→H | reliable | `f32 delta` (a change in the client's own wallet; must be finite) |
| 40 | TimeSync | H→C | reliable | `u32 days`, `u8 hours` (<24), `u8 minutes` (<60), `f32 timeOfDay`, `f32 skyTime`, `f32 skyInternalTime` |
| 50 | ShelfContents | H→C | reliable | `u32 shelfNetId`, `u8 count`, then `count × {str itemClass, i32 amount}` (everything on the shelf) |
| 51 | ShelfStock | H→C | reliable | `u32 shelfNetId`, `str itemClass`, `i32 amount` (≥ 0) |
| 52 | ShelfDelta | C→H | reliable | `u32 shelfNetId`, `str itemClass`, `i32 delta` (≠ 0) |
| 53 | WarehouseContents | H→C | reliable | `u8 count`, then `count × {str itemClass, i32 amount}` (the whole warehouse) |
| 54 | WarehouseStock | H→C | reliable | `str itemClass`, `i32 amount` (≥ 0) |
| 55 | WarehouseDelta | C→H | reliable | `str itemClass`, `i32 delta` (≠ 0) |
| 60 | LockClaim | C→H | reliable | `u32 stationNetId` (the client started using a register or pump) |
| 61 | LockRelease | C→H | reliable | `u32 stationNetId` |
| 62 | LockState | H→C | reliable | `u32 stationNetId`, `u8 holder` (0 = free) |

- **Strings:** `u8 length` followed by UTF-8 bytes (max 255).
- **Transform relay:** clients send their own `PlayerTransform` at 20 Hz, and the host relays it to the other clients.
- **Interpolation:** receivers buffer 100 ms and interpolate.
- **Protocol version:** 7. Version 2 added `EntityBind` and `EntityGone`; version 3 added `MoneyState` and `MoneyDelta`; version 4 added `TimeSync`; version 5 added `ShelfContents`, `ShelfStock` and `ShelfDelta`; version 6 added `LockClaim`, `LockRelease` and `LockState`; version 7 added `WarehouseContents`, `WarehouseStock` and `WarehouseDelta`.
- **Station locks:** the first claim wins. A losing claim gets a `LockState` naming the holder, joining players get every held lock, and a leaving player's locks are freed.
- **Shelves:** products are named by class path (for example `/Game/Blueprints/Items/Food/Food_1.Food_1_C`). See `docs/systems/shop.md`, "Implemented: shared shelf contents".
- **Time:** the host sends `TimeSync` once per game minute (1 real second) and to each joining player. The fields are copied raw from `AGSSGameState.TimeStruct` and the sky's `Time of Day` / `Internal Time of Day`. Clients only apply it when their clock is 2 or more game minutes off. See `docs/systems/time.md`.
- **Money:** one wallet per session, owned by the host. See `docs/systems/money.md`, "Implemented: shared wallet".

## Entities

Later messages name world objects by `u32 netId`. The host assigns the ids, and the `EntityBind` message tells clients which local actor each id means.
- **Kind 1, path:** an actor loaded with the level (`RF_WasLoaded`). `key` is its object path, for example `/Game/DriveableCar_basic/Maps/DemoMapka.DemoMapka:PersistentLevel.FuelStation_Bp_2`. The client looks it up with `StaticFindObject`.
- **Kind 2, placed:** an actor spawned at runtime on every machine, for example a shelf the save recreates. Its object name differs per machine. `key` is its class path. The client picks the nearest unbound actor of exactly that class within 10 cm of `pos`.
- **Snapshot:** right after `Welcome`, the host sends one `EntityBind` per known entity to the new client. Later additions are broadcast.
- **Removal:** when the host's actor is destroyed, it sends `EntityGone`.
- **Unresolved ids:** the client retries them every 2 s, because the actor may not have loaded yet. A system that spawns its own replica can bind it directly.
- **Lifetime:** ids only live for one session. Leaving the session or changing map clears them.
