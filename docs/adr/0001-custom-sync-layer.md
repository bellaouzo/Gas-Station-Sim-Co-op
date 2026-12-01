# 1. Custom sync layer instead of Unreal replication

- **Date:** 2026-12-01
- **Status:** Accepted

## Context

Gas Station Simulator (UE 4.27) is single-player. Its network stack is compiled in, so we ran a spike (`docs/findings.md`, attempts 1-4):
- With the EOS P2P driver turned off, a listen server loads the save, and a second instance connects and receives a PlayerController.
- Within about 4 s, **both** host and client crash with null-pointer reads inside the game's own Blueprint/native logic.

There is no PDB, so we can't see which code crashed, and every gameplay Blueprint would need patching to be multiplayer-aware.

## Decision

Each player runs an ordinary **standalone** game. The GSSCoop C++ mod (UE4SS) syncs state over its own **ENet** UDP connection:
- The host is authoritative.
- Remote players appear as **puppet actors** spawned by the mod.
- Clients send requests for world changes, and the host applies them and broadcasts the results.

## Consequences

**Good:**
- The game never sees a second player, so its single-player assumptions hold.
- We control exactly what is synced and when.

**Bad:**
- Every shared system (money, stock, customers, pumps, time) needs explicit sync code and hooks found in the game's Blueprints.
- Both players should start from the same save. Save transfer is future work.

**Notes:**
- The `bIsUsingP2PSockets=False` override (`scripts/net-override.ps1`) isn't needed for this approach.
- Native replication could be revisited later for narrow cases.
