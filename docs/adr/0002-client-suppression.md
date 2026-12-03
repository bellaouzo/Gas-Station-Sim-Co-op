# 2. Skipping host-only game logic on clients

- **Date:** 2026-12-01
- **Status:** Accepted. The default changed to `1` on 2026-12-02, once customers replicated, and the setting was then folded into `ShareCustomers` (see the end).

## Context

Under ADR 0001 every player runs a full single-player game. A client's game would still spawn its own customers, pay into its own wallet, roll its own random events and advance its own timers. The RNG is global and unseeded, so nothing can be kept in step by seeding. Host-only logic has to be **skipped** on clients, and the host's results applied instead.

UE4SS offers three ways in, and they differ in whether they can skip the original call:
- **`UObjectGlobals::RegisterHook`** on a UFunction (what Lua `RegisterHook` uses). It swaps the native `Func` pointer or listens to Blueprint calls. It gives pre and post callbacks, but **always calls the original**.
- **`Hook::RegisterProcessLocalScriptFunctionPreCallback`**. It runs before every Blueprint function body. Its callback data has `PreventOriginalFunctionCall()`, and the detour honours it (`DetourInstance.hpp`).
- **`Hook::RegisterProcessEventPreCallback`**. It runs before every `ProcessEvent` and has the same skip.

A native called directly from Blueprint bytecode goes through neither detour. Its `Func` thunk is invoked straight from the bytecode interpreter, and skipping it would mean replacing the thunk and stepping its parameters by hand.

## Decision

- **`HookRegistry::block(path, system, fn)`** declares a skip. `fn` returns true to skip that call.
  - **Blueprint functions** are skipped in the shared `ProcessLocalScriptFunction` pre-callback. The caller (`ProcessScriptFunction`) still copies out params and frees the frame. Out params and the return value keep their initial values.
  - **Native functions** are skipped in a `ProcessEvent` pre-callback. That covers calls from C++, timers, delegates, and Blueprint native events without a Blueprint override.
  - Observers (`pre`/`post`) don't run for a skipped call. The post callback learns this from `OriginalFunctionCallPrevented()`.
- **Natives reached from bytecode are not skipped.** We skip their Blueprint caller instead. For example, `AIManager_BP_C:TrySpawnVehicle` is skipped, which also covers the native `AIManager:TrySpawnVehicle` that the Blueprint calls. We don't patch `Func` thunks.
- **`ClientAuthority`** owns the rule list and turns skipping on with `[Features] SuppressClientLogic`:
  - `0` (default): never.
  - `1`: only while joined as a client.
  - `2`: always, for testing on one instance.
- **The default stays `0` until customers replicate from the host.** With `1`, the first two-instance test showed the client's station staying empty: suppression worked, but nothing replaced the skipped spawns. Turning on `1` by default is part of customer replication.
- **A system's rules are added only once the host replicates that system.** Skipping without a replacement just removes a feature from the client.
  - The first rules cover customer spawning (`customers.md`): the Blueprint `TrySpawnVehicle` and six native spawn entries on `UAIManager`.
  - Money, time, orders and fuel rules come with their sync work. The candidate lists are in the Hook points tables of `docs/systems/*.md`.

## Consequences

**Good:**
- One mechanism covers every Blueprint function, and Blueprint functions are where most of the game's logic lives.
- Skips are data: a path and a reason. Each one logs the first time it fires.
- Nothing is patched in memory beyond what UE4SS already detours.

**Bad:**
- A native that is only ever called from bytecode can't be skipped directly. If its Blueprint caller does more than we want to skip, we need a narrower lever (a game setting such as `SetMaxVehiclesOnMap(0)`, or writing back state after the call).
- Skipping a Blueprint function leaves its return value at whatever the caller initialised. That is fine for the void functions skipped so far, but it must be checked for each rule.
- The `ProcessEvent` callback runs on every `ProcessEvent` call. It costs one hash lookup when any native block exists.

## Update, 2026-12-02

Customers and their cars now replicate from the host (protocols 10 to 22), and clients can serve them at registers and pumps. The default is now `1`, as planned above.

The settings were renamed the same day and `SuppressClientLogic` was removed:
- `[Sharing] ShareCustomers=on` (the default) skips the rules while joined as a client, as `1` did. `off` never skips them.
- `[Debug] AlwaysHideOwnCustomers=on` skips them always, as `2` did.
- An old `GSSCoop.ini` is moved over on the next start: `2` becomes `AlwaysHideOwnCustomers=on`, and `0` or `1` follow `ShareCustomers`.

## Update, 2026-12-03

Rules may also skip a client's call that acts on the host's customers or cars, even when nothing replicates its result yet. Exit points destroying replica cars and the fuel price board closing the pumps (which sends replicas home) are skipped for that reason. Graffiti and sandstorm events are skipped before their spawn sync exists: a client without them is better than a client with its own.
