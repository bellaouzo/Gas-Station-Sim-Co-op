# Desync check

> **Status:** syncing (`game/session/DesyncCheck`, `core/sync/StateDigest`, `core/sync/LevelSet`). Always on.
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
| 64 | sublevels | `BuildingShare::level_set()`: the loaded streaming sublevels that count (below) | count or the hash differ |

Shelf counts are dropped on both sides when the shelf leaves the entity table (stored, or its level unloaded), so a removed shelf isn't hashed by the players who saw it and missed by one who joined later.

A part is only compared when both digests carry it (its system runs and has a reading). The client also skips a part while host updates for it are still waiting to be applied: money held because the wallet couldn't be read, shelf or warehouse counts not yet in the game (including one kept back while the host still owes an answer to a newer change made here), or a delivery pallet the warehouse still expects.

Hashes are FNV-1a 64 (`core/Hash.h`) folded to 32 bits. They only need to tell two honest copies apart.

## Limits

- **Two strikes.** One check that differs is normal: an update can be on its way while the digest is read. Only a second one in a row counts. Every request starts the count again.
- **Gives up after 3 requests.** A part asked for 3 times without ever matching in between is logged once and not asked for again until a check finds it matching. This stops a loop when the client's game can't take the host's value (a shelf that holds less, for example).
- **Host rate limit.** A player gets at most one resync per 15 s; extra requests are dropped.

## Resync

`SyncSystems::resync` sends the player what `joined()` would for the asked parts, without adding a puppet:

| Part | Sent again | On the client |
|---|---|---|
| entities | `EntityBind` for every entity, then `EntitiesSynced` | A bind that matches the id's current description and still has a live actor is skipped. Others are rebound as on joining. Then ids the client has and the host didn't send are dropped, as if by `EntityGone` |
| money | `MoneyState` | Same as any balance broadcast |
| time | `TimeSync` | Snaps only if 2 or more minutes off, as always |
| shelves | `ShelfContents` for every shelf | Full replacement, as on joining |
| warehouse | `WarehouseContents` | Full replacement, as on joining |
| fuel tank | `TankLevel` | Same as any level broadcast |
| sublevels | `LevelSet`: every counted sublevel loaded on the host | Diffs it with its own set, logs the names once and applies the host's state to each level that differs (below) |

The binds go out in id order with nothing between them and `EntitiesSynced{count}`, and the reliable channel keeps that order, so the client's last `count` binds are exactly the host's table at that moment. Anything the host added or removed before then reached the client first; anything after comes after. The client only drops ids when those last binds are `count` long and ascending; otherwise it logs a warning and keeps everything. A client's entity table only holds ids from the host's `EntityBind`, so there are no ids of its own to protect.

## Sublevels

`LevelStreams` only follows the sublevels purchases name (`world.md`, risk 2), so this part compares the whole set (`core/sync/LevelSet`, `game/building/LevelStreams::readings`).

- **What counts:** every `LevelStreamingDynamic` entry with `bShouldBeLoaded` set, by short package name, with a bit for `bShouldBeVisible`. Only packages under `/Game/`: DLC plugins mount elsewhere, and the other machine may not own them. Left out because each machine streams them for itself: short names containing `quest` (quest zones, `AirStrip_Quest_*`), ending in `_Sequencer` or `_Seq`, anything under `/Game/Sequencers/`, `Prologue_Basketball_Destroyed` and `UpgradeLevel`.
- **Hash:** FNV-1a over the sorted lower-case names, each with its length and visibility.
- **Previews:** while a machine's PC screen (`WBP_MainPC`) is open, it leaves the part out (host) or skips it (client), since the decoration and camper screens load previews for that player only. The host doesn't answer a sublevel resync then either; the client asks again.
- **Needs `[Sharing] ShareBuilding`:** without `BuildingShare` running the part is left out.
- **Resync:** the client diffs the host's `LevelSet` with its own set and hands the differences to `BuildingShare`, which applies them as it applies `LevelState` (`SetShouldBeLoaded` / `SetShouldBeVisible`; `sublevel X ... like the host's`). Levels loaded only on the client are unloaded.

## Log lines

- Client, warning: `out of sync with the host on <parts>: <values>; asking for them again`.
- Client, warning: `<parts> still differ after 3 resyncs; not asking again until they match`.
- Host, info: `player N is out of sync on <parts>; sending them again`.
- Client, warning, once per difference until the sublevels match again: `sublevels differ from the host's: loaded only on the host: A, B; loaded only here: C; shown on the host but hidden here: D; hidden on the host but shown here: E; changing them to match` (at most 20 names per list, then `and N more`).
- Client, info: `the host's N sublevels match the ones here now`, or `got the host's sublevels but can't read the ones here now (PC screen open or none found); not comparing them`.
- Host, info: `sending player N the K sublevels loaded here`, or `can't send player N the sublevels now (...); it will ask again`.
- Client, info, after an entities resync: `resync: the host has N entities; dropped K it doesn't have, e.g. path 12, placed 40`.
- Client, warning: `the host resent N entities but they didn't arrive as one list; keeping the ones it didn't name`.
- The state dump shows how many digests were compared and resyncs asked for or sent.
