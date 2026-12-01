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

- **Strings:** `u8 length` followed by UTF-8 bytes (max 255).
- **Transform relay:** clients send their own `PlayerTransform` at 20 Hz, and the host relays it to the other clients.
- **Interpolation:** receivers buffer 100 ms and interpolate.
