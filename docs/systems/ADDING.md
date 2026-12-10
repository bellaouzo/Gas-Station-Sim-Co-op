# Adding a synced system

A checklist for wiring a new game system into co-op. Every existing system follows the same shape, and the shared wallet is the smallest complete example: `core/sync/MoneySync`, `game/economy/MoneyShare` and `game/economy/Wallet`. Paths below are under `mod/GSSCoop/src/` unless they start with `mod/`, `docs/` or `scripts/`.

## Before you start

- Read `docs/systems/<system>.md`. It has the hook paths, the state that has to match and the authority plan (who decides each change). If the doc doesn't exist or has no authority plan yet, map the system first (see `README.md` in this folder).
- Decide what the host owns. The usual answer is everything: clients report what they did, the host applies it and sends the result back. Anything random is rolled on the host only.
- Check the Trello card for the sync work and move it to In Progress.

## Generic pieces

Much of the game's state needs no logic of its own: the host's value or call just has to happen on every client. Two tables in `game/mirror/MirrorTables.cpp` cover that without a new module or message. Check them before starting at step 1.

| Piece | Use it when | Setting |
|---|---|---|
| Field mirror (`game/mirror/FieldMirror`) | Clients only show or read a value the host owns: prices, levels, unlock flags, counters. The whole value is the truth, and a client never changes it itself | `[Sharing] CopyHostValues` |
| Call forwarding (`game/mirror/CallForward`) | Running the same function on the client gives the same result: a setter with a value the host decided, an "Update..." or display event. Mark it `block_local` when the client's own call must not run (host-only logic) | `[Sharing] RepeatHostEvents` |
| A custom module (steps 1 to 9) | Clients act and the host must approve or merge it (deltas, locks, purchases), high-rate streams, spawning actors, or values that don't survive as text | its own |

One row each:

```cpp
// FieldEntry: name, target, class, properties, period (s), update function on the client, own switch
{"fuel sell prices", Target::Singleton, L"TrafficManagerSubsystem", "FuelSellPrices", 1.0, nullptr, nullptr},
// CallEntry: function path, target, block_local, parameters left at their default, own switch
{"/Script/GSS2.TrafficManagerSubsystem:SetFuelSellPrice", Target::Singleton, false, "ActionInstigator", nullptr},
```

- **Targets:** `Target::Singleton` finds the one live object of the class on each machine (the GameState, a subsystem), never by path, since runtime names differ. `Target::Customers` (calls only) sends the host's customer by its `CustomerSpawn` id and replays the call on the client's replica. `Target::Entities` means every actor of the class in `EntityRegistry` for fields, and the actor the function ran on for calls. Register the class first (step 8).
- **Update function:** many values only redraw through a setter or an update event (the `docs/systems/` docs name them). Put its full path (`/Script/GSS2.Class:Function`) in the field entry; the client calls it with default arguments after writing a changed value, on the written object if it is of that class, otherwise on the class's live object.
- **Arguments:** every input parameter is sent as text. List the ones that won't import on the client (an object of the host's world such as an instigator) in the parameters left at their default.
- **New rows** ship on: leave the switch `nullptr`, so the row follows the table's `[Sharing]` setting (on by default), and add it to the README's "What syncs" in the same change. Don't add `[Debug] Test...` switches; a row that turns out wrong gets fixed or removed.
- **The wire:** rows are sent by index, so adding, removing or reordering one needs a `k_protocol_version` bump. No message or codec changes.
- **Limits:**
  - A value or argument must survive `ExportTextItem` and `ImportText`: numbers, bools, enums, names, strings, structs and arrays of them do. Object references only import if the same path exists on the client (level actors, assets), not runtime-spawned objects. Each text is at most 4096 bytes.
  - Out parameters and return values aren't sent, so a function whose result the client needs back isn't a fit.
  - The host sends a field only when it changes. A value the client's own game changes stays wrong until the host's next change, so block or skip the client logic that changes it (step 7).
  - A listed call made inside another listed call isn't sent on its own. Natives called straight from Blueprint bytecode can't be blocked on the client (ADR 0002); block their Blueprint caller in `ClientAuthority` instead.

## 1. Scaffold and pure logic in `core/sync/`

- Run `.\scripts\new-system.ps1 -Name <X> [-Folder <game subfolder>]` (`-Folder` is the `game/` subfolder, such as `shop`, and defaults to the name in snake case). It writes:
  - `core/sync/<X>Sync.h` and `.cpp`, an empty class for the bookkeeping;
  - `mod/tests/test_<x>.cpp` with one passing test;
  - `game/<folder>/<X>Share.h` and `.cpp`, the game module from step 3: a `SyncSystem` with `routes`, `start`, `stop`, `tick` and `on_join` stubs;
  - all three `.cpp` files in `mod/GSSCoop/CMakeLists.txt` and `mod/tests/CMakeLists.txt`.

  It then prints the steps left to do by hand with their file paths. `-WhatIf` shows what it would change, and `-Remove` deletes the files and CMake lines again.
- Put the bookkeeping in `<X>Sync`: change detection, validation, tables keyed by net id. Plain structs in and out, no UE4SS or Unreal headers (`core/` never includes them).
- Tests register themselves with `TEST(name)` from `mod/tests/Check.h`; there is no other registration. `test_money.cpp` is a good template, including a session test that routes messages through `StubTransport`.
- Run them with `.\scripts\build.ps1 -Tests`.

## 2. Wire messages

- Pick free ids in `core/protocol/MsgType.h`. Systems use blocks of ten (30 money, 50 stock, 60 locks, 80 customers).
- Add a struct per message. They go in the system's own header in `core/protocol/`, like `StockMessages.h`, included from `Protocol.h`. Code that uses the messages includes that header, never `Protocol.h` (see "Keeping builds fast" in `docs/BUILDING.md`). List the wire fields in order as `k_fields`, and reject bad values in `valid()`:

  ```cpp
  struct ShelfDeltaMsg
  {
      static constexpr MsgType k_type = MsgType::ShelfDelta;
      static constexpr Direction k_dir = Direction::ToHost;
      NetId shelf{k_no_entity};
      std::string item;
      std::int32_t delta{};

      static constexpr auto k_fields = std::tuple{&ShelfDeltaMsg::shelf, &ShelfDeltaMsg::item, &ShelfDeltaMsg::delta};
      bool valid() const { return shelf != k_no_entity && !item.empty() && delta != 0; }
  };
  ```

  - `core/protocol/Fields.h` encodes and decodes it; there is no codec to write. Field types: `u8` to `u32`, `i8` to `i32`, `float`, `double`, `bool`, enums, `std::string`, `Vec3`, `Rot3`, `Bytes`, and `std::vector` of any of these or of a struct that has its own `k_fields` (and maybe `valid()`, checked per entry). Lists and strings carry a `u8` length.
  - `valid()` runs after the fields are read and is optional. Reject anything out of range there: non-finite floats, zero ids, bad enums. `core/protocol/Checks.h` has `plausible_pos` and friends.
  - A message that needs something the field list can't say (a list capped below 255, a different count size, a check that stops reading early) gets a hand-written `write`/`read` pair declared in `core/protocol/Codec.h` and implemented in `SessionCodec.cpp` or a new `<X>Codec.cpp` added to both CMake lists. Leave out `k_fields` then.
- Add every struct to the `Message` variant in `Protocol.h`. `Protocol.cpp` fails to compile if two messages share a type, and decodes through the variant, so nothing else needs a switch.
- `test_fields.cpp` already round-trips every field-list message in the variant with sample values, and checks that truncated and padded copies are rejected. Add a test for each value `valid()` should reject, to `test_protocol.cpp` or your own test file.
- Give each message its direction as `k_dir`, on the line after `k_type`: `ToHost` for client reports, `ToClient` for host state, `Both` for streams the host relays. A message that arrives the other way is dropped, and so is one no system takes.
- Bump `k_protocol_version` in `core/Version.h`.
- Update `docs/protocol.md`: a row in the message table (type, name, direction, channel, fields with their limits), the version history sentence under "Protocol version", and a short paragraph if the system has rules a reader needs.

## 3. The game module

Fill in `game/<folder>/<X>Share.h` and `.cpp` from the scaffold. It derives from `SyncSystem` (`game/SyncSystem.h`), whose methods all default to doing nothing. Model it on `MoneyShare`:

- `routes(SyncRouter&)`: take each message the system handles, with a handler that gets the context, the sender and the message:

  ```cpp
  router.on<core::MoneyDeltaMsg>(
      [this](SyncContext& ctx, core::PlayerId from, const core::MoneyDeltaMsg& m) { on_delta(ctx, from, m.delta); });
  ```

  The router checks the direction, so a handler only runs on the side the message is for. `from` is the sending client on the host and `k_host_player` on a client; messages the host relays carry their player inside (`NozzlePoseMsg::sender`). Several systems may take the same message; they run in list order.
- `start(SyncContext&)` and `stop()`: reset state. The base keeps `m_role` and `m_running`; every other method returns early when not running.
- `tick(SyncContext& ctx)`: read the local game state, ask the core class what changed, then
  - host: `ctx.out.broadcast(...)` the new state,
  - client: `ctx.out.to_host(...)` the change.
- `on_join(SyncContext& ctx, core::PlayerId id)`: host only; send the joiner a full snapshot with `ctx.out.to_player(id, ...)`. `on_left` runs on both sides.
- Handlers:
  - host, for client reports: validate, apply to its own game, broadcast the result (`MoneyShare::on_delta`);
  - client, for host state: report any local change made since the last tick first so it isn't lost, then apply the host's value (`MoneyShare::on_state`).
- `ctx.out` is the one outbox. Everything queued there is sent in order after the event or tick, so it is also the way to send from a hook callback or the UI.
- Touch the game only through helpers in `game/engine/`: `FunctionCall` to call a UFunction through ProcessEvent with named parameters (plain-data parameters only, see its header), `ActorRead` for common reads. Keep the game calls in their own small class when there are several (`Wallet` for money).
- Pass `core::Channel::Unreliable` only for high-rate streams where a lost packet is replaced by the next one (`AiTransforms`).
- Log through `game/engine/Log.h` with a short subsystem name (`log_info("money", ...)`). Log a failure once, then disable the feature and keep the game running.
- Never keep a `UObject*` across frames without a weak pointer that is checked on every use.
- Counts the host owns and clients change (shelves, the warehouse) can use `core/sync/StockReplica` for the pending, apply and report logic.

## 4. Wire it into `game/SyncSystems`

- Add the member to `game/SyncSystems.h` (`MoneyShare m_money;`), after anything it takes in its constructor.
- Add one line to the list in the `SyncSystems` constructor with the config flag that starts it. The list is the tick order and is stopped in reverse. Set the last field when its hooks must be installed even while it is switched off.
- Hooks are installed once when the mod loads, not per session, so their callbacks must check that the system is running.
- `update(world, pawn, now)` is the per-frame hook for work that needs the world or local pawn (moving replicas); most systems don't need it.

## 5. Config flag

- Add a `bool` under `// [Sharing]` in `platform/Config.h`, default on.
- In `platform/Config.cpp`, add the key with a one-line player-facing comment to the `[Sharing]` block of the default INI text, and read it with `switch_on(path, L"Sharing", L"<Key>", ...)` next to the others.
- Keys are plain player words (`ShareWarehouse`, `OnePlayerPerStation`). Renaming an existing key needs an entry in the rename table in the same file.
- `mod/tests/test_config.cpp` covers loading; extend it if the key needs anything special.

## 6. Hooks

`game/engine/HookRegistry.h` hooks a UFunction by path string (`/Script/GSS2.Class:Function` for natives, `/Game/.../Asset.Asset_C:Function` for Blueprints):

- `pre`, `post` or `on` to observe a call, with parameters read by name (`call.get<float>("PlayRate")` in `CustomerShare.cpp`).
- `block` to skip it. Blueprint functions are skipped in the `ProcessLocalScriptFunction` pre-callback, natives in a `ProcessEvent` pre-callback. A native called straight from Blueprint bytecode can't be skipped; block its Blueprint caller instead (ADR 0002).
- Natives use UE4SS `RegisterHook`; Blueprint functions share one `ProcessLocalScriptFunction` callback. Functions that aren't loaded yet are retried every 2 s, so a hook can be declared before the map loads.
- Polling state from `tick()` is often simpler and safer than a hook. Most systems poll twice a second and use hooks only for events that a poll would miss.

## 7. Stopping the client's own logic

If the client's game would make the same decision itself (spawning, rolling dice, timers), skip it there once the host's result replicates:

- Add the function to `k_rules` in `game/customers/ClientAuthority.cpp` with a short description. Rules apply only while joined as a client with suppression on.
- Only add a rule once the host's side replicates. Skipping without a replacement just removes the feature from the client.
- If the rule needs a new reason or changes the approach, note it in `docs/adr/0002-client-suppression.md`.

## 8. Shared actors and player actions

- **Actors both sides refer to** go through `game/engine/EntityRegistry`. Station actors by native class are listed in `k_shared_actor_classes` in `SyncSystems.cpp`; the host registers them at session start and sends joiners a snapshot. Systems that spawn their own actors take ids with `allocate_id()`. On the wire, refer to these actors by `NetId`, never by path.
- **Actions the host must approve** (buying, claiming, anything that can fail) use the request and result pattern in `core/session/Actions.h`, through `game/PlayerActions`. Take it in the constructor, register the host's handler with `handle(action, ...)` in `install`, and on the client call `request(ctx, ...)`; `done` gets the outcome, or `TimedOut` after 10 s. An accepted action can broadcast `ActionApplied`, which `listen` hears on every client. This needs no new message types.

## 9. Docs and finish

- `README.md`: a row in "What syncs" with its setting, the "Current as of protocol N" line, and the "Not synced yet" list.
- `CHANGELOG.md`: a line under Unreleased with the protocol version and the setting.
- `docs/protocol.md`: as in step 2.
- `docs/ARCHITECTURE.md`: a codemap entry for a new module or folder.
- `docs/systems/<system>.md`: an `### Implemented: <what> (protocol N, game/<path>)` subsection under the sync design, and the status line moved to `syncing`.
- Run `.\scripts\check-size.ps1` and fix any FAIL.
- Run `.\scripts\build.ps1 -Tests`, then a two-player test in game.
- Move the Trello card along and add cards for anything left over.
