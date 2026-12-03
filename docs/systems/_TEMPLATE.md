# <System name>

> **Status:** draft | mapped | syncing | done.
> **Sources:** trace file(s) in `research/traces/`, dump build (e.g. `research/dumps/build-22000268`).
> **Needed by:** sync cards this doc unblocks.

## Summary

Explain in 2-3 sentences what this system does in the game and why co-op needs it synced.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AExample` (`/Script/GSS2.Example`) | native | ... |
| `Example_BP_C` (`/Game/Blueprints/...`) | BP | ... |

## State

This section lists the data that must be identical on every machine.

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|

## Flow

The call sequence observed in traces. Use the real function names, in order.

1. `Class:Function` (source S/N/E): what happens

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `Class:Function` | post | detect X on host, then broadcast |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| ... | host | suppress local logic, apply host result |

## Sync design (draft)

The messages this system needs. When implementing them, move them into `docs/protocol.md` and bump `k_protocol_version`.

| Message | Dir | Channel | Fields |
|---|---|---|---|

## Open questions / next traces

- [ ] ...

## Sources

- Trace: `research/traces/...`
- Headers: `research/dumps/build-22000268/CXXHeaderDump/<file>.hpp`
