# Architecture

GSSCoop adds co-op to Gas Station Simulator (UE 4.27) **without** Unreal replication:
- Every player runs a normal single-player game.
- A UE4SS C++ mod connects the games over ENet, and the host is authoritative.
- The reasons are in `docs/adr/0001-custom-sync-layer.md`.

Milestone 1 (current) syncs player positions only. Remote players appear as puppet actors.

## Data flow

```
 keybind (UE4SS update thread)      EngineTick pre-hook (GAME THREAD)                 ENet thread
 ─────────────────────────────      ──────────────────────────────────                ───────────
 F7/F8 + own-window focus  ──flag──▶ CoopController::tick()
                                      ├─ handle_requests: start/stop session
                                      ├─ pump_network:  EnetTransport::poll() ◀──queue── enet_host_service
                                      │                 Session::handle() → SessionEvents
                                      │                 apply(): PuppetManager add/remove/push
                                      ├─ send_local_pose (20 Hz): LocalPlayer::sample()
                                      │                 Session::send_local_pose() ──queue──▶ enet send
                                      └─ PuppetManager::update(): Interpolator → spawn/move actors
```

## Codemap (`mod/GSSCoop/src`)

### `core/`: pure logic, no UE4SS, unit-tested
- **`Types`:** `Pose`, `PlayerTransform`, ids.
- **`Version`:** the mod version, `k_protocol_version`, and tuning constants.
- **`Bytes`, `Protocol`:** the binary wire format from `docs/protocol.md`. `decode` rejects anything malformed.
- **`Transport`:** the abstract send/disconnect interface, plus `TransportEvent`.
- **`Session`:** the host/client handshake and relay state machine. It emits `SessionEvent`s.
  - The host assigns player ids, checks the protocol version and map, relays transforms, and overwrites spoofed ids.
- **`Interpolator`:** a 100 ms snapshot buffer per remote player.
  - Maps the sender's clock onto the local clock with a running minimum offset.
  - Extrapolates briefly when snapshots stop arriving.

### `net/`: no UE4SS
- **`EnetTransport`:** implements `core::Transport`.
  - One ENet thread per session, with mutex-guarded in and out queues.
  - Channel 0 is reliable; channel 1 is unreliable and sequenced.

### `platform/`: Win32 helpers, no UE4SS
- **`Config`:** `GSSCoop.ini`, generated with commented defaults.
- **`Platform`:** a monotonic clock and `own_window_has_focus`.

### `game/`: the only layer that includes UE4SS/Unreal headers
- **`CoopController`:** owns the transport, session, local player and puppets. It's driven by `tick()`.
- **`LocalPlayer`:** finds the local `PlayerController` (the one that owns a `Player`) and reads its pawn's transform.
- **`PuppetManager`:** spawns a scaled `StaticMeshActor` cube per remote player and moves it each frame.
- **`Log`:** the `[GSSCoop/<subsystem>]` logging prefix.

### Other
- **`dllmain.cpp`:** the UE4SS entry (`start_mod`/`uninstall_mod`), keybinds, and the EngineTick hook registration.
- **`mod/GSSCoop/tests/`:** a standalone test executable (core + net + ENet, no UE4SS). Run it with `scripts/build.ps1 -Tests`.

## Invariants

- **UObjects are touched only on the game thread.** In practice that means inside the EngineTick hook, through `CoopController::tick()`.
- **The game thread never blocks on the network.**
  - The ENet thread never calls UE4SS or Unreal.
  - Keybind callbacks only set atomics.
- **Layering:** `core/`, `net/` and `platform/` never include UE4SS headers. Dependencies point `game → net → core`.
- **Weak references:** UObjects are held via `FWeakObjectPtr` and re-checked every use.
  - A map change silently invalidates puppets, and they respawn.
  - A map change during a session ends the session.
- **Fail soft:** a missing class, function or mesh logs once and disables that one feature. Nothing asserts on game state.
- **Pinned ABI:** `external/RE-UE4SS` is pinned to the UE4SS release that is installed (v4.0.0). Never ship our own `UE4SS.dll`.

## Known limits (milestone 1)

- Both players must load the same map (a save on `DemoMapka`). Nothing else is shared yet: money, customers and stock are still per player.
- Puppets are cubes with no animation or name tag.
