# Desync check

> **Status:** syncing (`game/session/DesyncCheck`, `core/sync/StateDigest`). Always on.
> **Needed by:** every shared system that only sends changes, so a lost or misapplied update would otherwise stay wrong until the client rejoins.

## Summary

Most shared state goes out as changes after the full copy a joiner gets. If one of those changes never takes on a client (the game refused it, an actor wasn't loaded yet, a bug), nothing put it right again before this check.

Every 10 s the host sends a `StateDigest`: a short summary of what it holds. The client builds the same summary from its own copies and compares. A part that differs on two checks in a row is logged with both values and the client asks for it again with `ResyncRequest`. The host answers by running that part's join messages for that player only.

## Parts

| Bit | Part | Read from (both sides) | Counts as different when |
|---|---|---|---|
| 1 | money | `MoneySync::known()` | more than 1 cent apart |
| 2 | time | the game clock, in minutes | more than `ClockSync::k_snap_minutes` (2) apart |
| 4 | entities | the entity table's ids | count or the hash of the sorted ids differ |
| 8 | shelves | `StockReplica::known_all()` of the shelves | hashes differ (items at 0 and empty shelves are left out) |
| 16 | warehouse | `StockReplica::known_all()` of the warehouse | hashes differ |
| 32 | fuel tank | `FuelTankSync::known()` | more than 2 L apart |

A part is only compared when both digests carry it (its system runs and has a reading). The client also skips a part while host updates for it are still waiting to be applied: money held because the wallet couldn't be read, shelf or warehouse counts not yet in the game, or a delivery pallet the warehouse still expects.

Hashes are FNV-1a 64 (`core/Hash.h`) folded to 32 bits. They only need to tell two honest copies apart.

## Limits

- **Two strikes.** One check that differs is normal: an update can be on its way while the digest is read. Only a second one in a row counts. Every request starts the count again.
- **Gives up after 3 requests.** A part asked for 3 times without ever matching in between is logged once and not asked for again until a check finds it matching. This stops a loop when the client's game can't take the host's value (a shelf that holds less, for example).
- **Host rate limit.** A player gets at most one resync per 30 s; extra requests are dropped.

## Resync

`SyncSystems::resync` sends the player what `joined()` would for the asked parts, without adding a puppet:

| Part | Sent again | On the client |
|---|---|---|
| entities | `EntityBind` for every entity | A bind that matches the id's current description and still has a live actor is skipped. Others are rebound as on joining. Entities the client has and the host doesn't are not removed |
| money | `MoneyState` | Same as any balance broadcast |
| time | `TimeSync` | Snaps only if 2 or more minutes off, as always |
| shelves | `ShelfContents` for every shelf | Full replacement, as on joining |
| warehouse | `WarehouseContents` | Full replacement, as on joining |
| fuel tank | `TankLevel` | Same as any level broadcast |

## Log lines

- Client, warning: `out of sync with the host on <parts>: <values>; asking for them again`.
- Client, warning: `<parts> still differ after 3 resyncs; not asking again until they match`.
- Host, info: `player N is out of sync on <parts>; sending them again`.
- The state dump shows how many digests were compared and resyncs asked for or sent.
