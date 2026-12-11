# Architecture

GSSCoop adds co-op to Gas Station Simulator (UE 4.27) **without** Unreal replication:
- Every player runs a normal single-player game.
- A UE4SS C++ mod connects the games over ENet or Steam networking, and the host is authoritative.
- Steam transport choices are in `docs/adr/0003-steam-transport.md`.
- The reasons are in `docs/adr/0001-custom-sync-layer.md`.

The mod currently syncs player positions, money, the clock, shelves, the warehouse, register and pump locks, products in players' hands, dropped and thrown, and the host's customers (clients show them and can serve them at registers and pumps). Joining loads the host's save first. Remote players appear as puppet actors. The README's "What syncs" section is the player-facing list.

## Data flow

```
 keybind (UE4SS update thread)      EngineTick pre-hook (GAME THREAD)                 ENet thread
 ─────────────────────────────      ──────────────────────────────────                ───────────
 F6/F8 + own-window focus  ──flag──▶ CoopController::tick()
 Co-op tab (UE4SS GUI thread) ─cmd─▶  ├─ handle_requests / commands / lobby / menu: start/stop session
                                      ├─ NetStack::tick: Steam callbacks drained here
                                      ├─ pump_network:  Transport::poll() ◀──queue── enet_host_service
                                      │                 (SteamTransport polls Steam sockets right here)
                                      │                 Session::handle() → SessionEvents
                                      │                 SyncSystems: MessageRouter hands each message to the
                                      │                 systems that registered for it; Outbox flushed
                                      ├─ send_local_pose (20 Hz): LocalPlayer::sample()
                                      │                 Session::send_local_pose() ──queue──▶ enet send
                                      └─ SyncSystems::update / tick: Interpolator → move puppets and
                                                        replicas; poll and send shared state
```

## Codemap (`mod/GSSCoop/src`)

### `core/`: pure logic, no UE4SS, unit-tested
- **`Types`:** `Pose`, `PlayerTransform`, ids.
- **`Version`:** the mod version, `k_protocol_version`, and tuning constants.
- **`Bytes`:** `ByteWriter` and `ByteReader`, the little-endian primitives the wire format is built from.
- **`Transport`:** the abstract send/disconnect interface, plus `TransportEvent`. `send_failures()` counts sends the transport couldn't make.
- **`LogCategories`:** the extra-logging parts as a bitmask, the parser for `[Debug] ExtraLogging`, and which part each log subsystem belongs to.
- **`Every`:** the poll timer the systems use for work that runs every so many seconds.
- **`Hash`:** `Fnv1a`, the FNV-1a 64 hash used for room code keys and state digests.
- **`LossModel`:** a seeded bad connection: lag on both channels, and drops, duplicates and jitter on the unreliable one. Used by `LossyTransport` and the lossy session tests.
- **`DumpText`:** the text lines of the state dump for hooks, entities, stock and actions.
- **`UiState`:** the status (as one line for the panel, and in pieces for the overlay's status bar), the toast queue with a kind and lifetime per toast, and the player rows.
- **`HookTable`:** bookkeeping for declared game hooks: which still wait for their UFunction, when to retry, and which problems were already logged.

#### `core/protocol/`
- **`Protocol`, `*Messages`, `MsgType`:** the binary wire format from `docs/protocol.md`. Each system's message structs live in their own header (`StockMessages.h`, `SessionMessages.h`, ...); each names its type as `k_type` and, unless the session handles it, its direction as `k_dir` (to host, to clients or both). `Protocol.h` joins them into the `Message` variant and declares `decode`, which rejects anything malformed.
- **`Fields`:** the generic `write` and `read` for any struct that lists its wire fields as `k_fields` and checks itself with an optional `valid()` (range checks in `Checks.h`). Every message but Hello and Welcome uses it.
- **`Codec`:** the hand-written `write` and `read` for Hello and Welcome in `SessionCodec.cpp`: Hello stops reading at a foreign protocol version, and both carry the capped, sorted DLC list. `Decode.cpp` finds the reader by `k_type`, whichever style the message uses.
- **`Message`:** a struct over the variant of every message. Its copy, move and destructor are defined once in `Message.cpp`, because generating them in each file that holds a `Message` dominated build time.
- **`MessageRef`, `MessageList`:** one message of any type by reference (its type, direction and a pointer), and an owning list of messages to send later. Sending, queueing and routing take these, so only the session, the codec and code that reads a message of unknown type include `Protocol.h`; everything else includes just the message headers it uses. `encode` takes a `MessageRef`. See "Keeping builds fast" in `docs/BUILDING.md`.

#### `core/session/`
- **`Session`:** the host/client handshake (including the room code check) and relay state machine. It emits `SessionEvent`s. `tick` lets the host drop connections that never send Hello and save transfers that stall.
  - The host assigns player ids, checks the protocol version, game build, mod version and map, relays transforms, and overwrites spoofed ids. A differing DLC set only raises `DlcMismatch`.
  - `players()` lists everyone with ping; `kick()` rejects and drops a client.
  - `say_goodbye()` sends `Goodbye` before a deliberate close. A client ends on the host's `Goodbye` (with its reason), a close or a timeout, raising `Ended` once; a host drops a client that says goodbye at once.
  - The hello and welcome checks are in `SessionHandshake.cpp`. Every synced-state message reaches the game layer as one `ev::Received{from, msg}`.
  - Every send goes through `transmit()`, and every received packet is counted before it's decoded, in `NetStats` (packets and bytes in and out per message type). `send_failures()` is the transport's count since the session started.
- **`MessageRouter`:** per message type, the handlers systems registered. It reads each message's direction from its `k_dir`; a message arriving from the wrong side reaches no handler.
- **`Outbox`:** `to_host`, `broadcast`, `broadcast_except` and `to_player`, with the channel. Systems queue sends here, from hooks too; it is flushed after every session event and at the end of each tick.
- **`RoomCode`:** making, normalizing and matching room codes, and the hash a code-hosted Steam lobby is tagged with.
- **`RejoinTable`, `RejoinTicket`, `RejoinRetry`:** the host's player ids held for clients whose connection dropped, the client's `rejoin.txt` format, and when a client retries a lost host.
- **`Actions`:** the request/result pattern from `docs/protocol.md`. `ActionHost` maps action ids to handlers and turns a request into a result plus an optional `ActionApplied` broadcast. `ActionClient` hands out request ids, matches results, times requests out and calls listeners for broadcasts. `game/PlayerActions` runs them as a system; checkout, building and fuel price register their own action handlers. `CoopController` exposes `action_host()` / `request_action()`.
- **`WorldTransfer`:** CRC-32, `WorldSender` (the host's chunks, with a bounded unacknowledged window) and `WorldReceiver` (in-order assembly and the CRC check). `Session` uses them in fetch mode (`SessionWorld.cpp`): a client with `fetch_world` only downloads the host's save, and the host answers `WorldRequested` with `serve_world` or `refuse_world`.

#### `core/sync/`
- **`Authority`:** whether client suppression is on for a given mode, session and role.
- **`EntityTable`:** net ids to opaque local handles and back, host id allocation, and `match_placed` (nearest candidate within a tolerance).
- **`ClockSync`:** game-clock arithmetic: once-per-minute detection for the host, the 2-minute snap rule for clients, and repeated-snap detection.
- **`MoneySync`:** spots wallet changes by comparing readings with the last known balance; `plausible_money_delta` rejects garbage deltas.
- **`StockReplica`:** what shelves and the warehouse share: the host counts waiting to be applied, when a reading is due, applying them while reporting local changes first, and the clamped target for a delta.
- **`FuelTankSync`:** the shared fuel tank's bookkeeping: the last known level, the client's unreported change as a delta, a host level held until the tank can be read, and the clamped target for a delta.
- **`DeliverySync`:** delivery bookkeeping: which truck's pallet is given to whom, the client orders the host holds and when they go straight to the warehouse.
- **`VehicleCall`:** whether the host should queue a delivery vehicle for a client's order: queue it, already queued, wait for the one on the road, spawned, or lost (left the queue with no vehicle).
- **`FuelOrderSync`:** a client fuel order's growth check, and the litres the host holds per order until a tanker takes them or they are due for the tank.
- **`StateDigest`:** the desync check's digest of money, time, entities and stock, the compare with its tolerances, `DesyncTracker` (a part counts as out of sync after two checks in a row) and `ResyncLimiter` (one resync per player per 30 s).
- **`VehicleStates`:** the host's last sent `VehicleState` per customer car, and the client's flags held until a replica car exists.
- **`StockSync`:** per-shelf, per-product counts; spots changes between readings (a missing product counts as 0).
- **`LockTable`:** who holds which station; first claim wins, a leaving player's locks are freed.
- **`ServeClaims`:** the Serve action's args, the host's record of which client is serving which of its customers (first claim wins, a leaving player's claims are freed, and only the holder's checkout result is paid), and `ServeTracker`, which turns a client's "serving now" set into start and stop requests.
- **`CustomerTasks`:** what each host customer is doing. `stage_of` maps a task class to a stage (travelling, waiting, shopping, paying, fueling, service). The host side reports only changes; the client side mirrors `CustomerTask` and lists the customers at a station in arrival order.
- **`FieldSync`:** the field mirror's bookkeeping: when each entry is due, which fields' text changed since the host last sent them, the snapshot for joiners, and the client's values that wait for their object.
- **`BuildingSync`:** building levels, bought maps and purchase sublevels. The action args (tech node path, level, map name), the host's level record (`BuildingLevels`) and map set (`NameSet`), the client's choice between the live upgrade and the save-load path (`level_step`), the client's waiting levels and its own purchases to report (`BuildingFollower`, `MapFollower`), and `LevelTracker`, which sends sublevel changes only for 30 s after a purchase.
- **`CustomerRoster`:** the host's live customers and their cars by net id. The host side dedupes spawns, reuses a car's id for a second passenger and reports gone actors; the client side mirrors `CustomerSpawn` / `CustomerGone`.
- **`ItemTable`:** every shared item and who owns it. On the host it decides: one holder per item (a moving item can be caught), and only the owner releases, rests, streams or removes it; a leaving player's items go to the host. Clients mirror it.
- **`ItemMotion`:** `RestDetector` (a released item is at rest once its pose stays put for 0.75 s, or after 20 s) and `PoseGate` (send a pose when it changed, and once a second anyway).
- **`Interpolator`:** a 100 ms snapshot buffer per remote player.
  - Maps the sender's clock onto the local clock with a running minimum offset.
  - Extrapolates briefly when snapshots stop arriving.

### `net/`: no UE4SS
- **`SteamTransport`:** implements `core::Transport` over `ISteamNetworkingSockets` (P2P through Valve's relay). Game thread only: `poll()` runs the socket callbacks and reads messages. A client gives up after 15 s, and a connected peer that stops answering is dropped after 10 s (`TimeoutConnected`, set on every socket). A deliberate close flushes, lingers and carries end reason 1001 so the other side can tell it from a drop. Sends are left to Steam's batching and flushed once at the end of each tick (`Transport::flush`). A failed reliable send drops that peer at the next `poll()` with end reason 1002, and every socket gets a 2 MiB send buffer so a join's world transfer has room.
- **`SteamLobby`:** a friends-only lobby that carries the host's Steam ID, protocol version and room code (or, when hosting by code, a public lobby tagged with the code's hash that `find` looks up), the invite overlay, rich presence, and the three ways a friend arrives (invite accepted in game, "Join game" in Steam, or `+connect_lobby` when Steam launches the game). A client stays in the lobby it joined while it plays, and `HostLeft` reports the host leaving it (`LobbyChatUpdate`), which is how a crashed or closed host is often noticed first.
- **`MultiTransport`:** lets a host accept players over ENet and Steam at once, with its own peer ids mapped to each inner transport.
- **`LossyTransport`:** wraps the session's transport when `[Debug] NetLagMs`, `NetLossPercent` or `NetDuplicatePercent` is set, holding sends in a `LossModel` and releasing them when due. Held packets go out before a disconnect.
- **`EnetTransport`:** implements `core::Transport`. Packets are capped at 256 KiB. A host name (not an IPv4 address) is looked up on the ENet thread, and a name that can't be found ends the join with that reason.
  - One ENet thread per session (`EnetThread`), with mutex-guarded in and out queues.
  - Channel 0 is reliable; channel 1 is unreliable and sequenced.
  - A client gives up connecting after 5 s, and peers time out after 5 to 10 s. A `Disconnected` event says whether the peer said goodbye or was lost.
- **Shutdown:** UE4SS skips mod cleanup when the process exits, so `dllmain` watches for actors ending play with `Quit` and calls `CoopController::on_game_quit()`. That sends `Goodbye`, closes the network (the ENet thread is joined, Steam gets 250 ms to send) and leaves the world, which is being torn down, alone.

### `platform/`: no UE4SS
- **`Config`:** `GSSCoop.ini`, generated with commented defaults (uses `common/Ini`). Switches read `on`/`off` (`1`/`0` too). A file in the 0.1.0-alpha layout (`[Network]`, `[Features]`) is rewritten in the current one with its values, keeping the old file as `GSSCoop.old.ini`.
- **`WorldSave`:** save file helpers for joining: picking the host's save (newest since its world loaded, else the slot it loaded), the "has a save Continue can load" check, and writing the host's save over a client's saves for the same level.
- **`LogFiles`:** the per-instance log file name and pruning (the newest 20 are kept). Unit-tested.
- **`SaveGuard`:** backs up a client's world saves (`AutoSave*`, `GameSave_*`, `SaveSlots.sav`) to `Saved/GSSCoop/` on join and puts them back later. The save folder follows the engine's `-saveddirsuffix=<name>` flag (`Saved_<name>`) like the game does. It works on the files because the game saves from native code that no hook sees. The "armed" marker lives on disk, so a crash mid-session is recovered on the next start. Unit-tested.

#### `platform/steam/`
- **`SteamApi`, `SteamNetworking`, `SteamCallbacks`:** the Steamworks flat API resolved at run time from the `steam_api64.dll` the game already loaded (SDK v155), with our own minimal declarations in `SteamTypes.h`. Nothing works until the game has a Steam user, and then only from the game thread. Steam runs callbacks on the engine's thread; `SteamCallbacks` copies them into a queue that `drain()` dispatches on the game thread.

### `mod/common/` (static lib `GSSCommon`, shared by all C++ mods, no UE4SS)
- **`Platform`:** a monotonic clock, `own_window_has_focus`, `open_folder` and `env_var`.
- **`Ini`:** `ensure_ini`, `ini_string`, `ini_int` and `ini_write`.

### `game/`: the only layer that includes UE4SS/Unreal headers
- **`CoopController`:** owns the hook registry, network stack, session, local player and `SyncSystems`. It's driven by `tick()`: starts and stops sessions, pumps the network, handles the session-level events (welcome, refusal, world requests, the end) and runs the panel's commands, lobby events and the main menu flow. Notices a sync system raises for the player (`game/Notices.h`, taken with `SyncSystems::take_notices`) become toasts.
  - Stopping says goodbye with a reason (stopped, left the world, closing the game). A client whose session the host ended (goodbye, close, timeout, the host leaving the lobby, a refusal) goes through `leave_host`: it leaves the lobby, keeps the reason as the status for 20 s, and opens the main menu, since the world it is in is the host's.
- **`SyncSystem`:** the base every synced system derives from: `install`, `routes`, `start`, `stop`, `update`, `tick`, `on_join`, `on_left`, `dump`, `dump_state`, all no-ops by default (`dump_state` falls back to `dump`). Each call gets a `SyncContext` (session, entities, role, now, outbox).
- **`SyncSystems`:** the list of synced systems with the `[Sharing]` setting that switches each one on. Installs their hooks and message routes once, then loops over the list to start, tick, update and stop them (stop in reverse order) and to tell them about joins and leaves. A new system is one class plus one line in the list.
- **`DesyncCheck`:** the desync check. The host sends a `StateDigest` every 10 s; a client compares it with its own and asks for parts that stay different with `ResyncRequest`, which the host answers through `SyncSystems::resync` by running those systems' `on_join` again. Always on (`docs/systems/desync.md`).
  - Adding a system: `docs/systems/ADDING.md`.
- **`CoopDebug.cpp`:** the part of `CoopController` that writes the state dump (Shift+F6 or the Co-op tab's button): the session and players, `NetStats`, every hook, the entity table and each system's `dump_state`, between `state dump` and `end of state dump` lines.
- **`CoopJoin.cpp`:** the part of `CoopController` that starts sessions and gets a client to a host: menu buttons, Steam invites and lobbies, the no-save check, and `GSSCOOP_AUTO` (`host`, `join` or `join:<address>`), which hosts or joins from the main menu by itself for scripted tests.
- **`CoopRejoin.cpp`:** the part of `CoopController` that keeps the rejoin ticket, rejoins a lost host on its own and puts the player back where the connection dropped.

#### `game/engine/`
- **`HookRegistry`:** pre/post hooks on game UFunctions by path (`/Package.Class:Function`), with parameters read by name.
  - Natives use UE4SS's per-function `RegisterHook`. Blueprint functions share one `ProcessLocalScriptFunction` callback, looked up by `UFunction*`.
  - Functions that aren't loaded yet (Blueprints load with the map) are retried every 2 s; unloaded ones are looked for again. Each problem logs once.
  - Every call checks the hook's weak pointer against the called function, so a freed function's reused address can't fire the wrong hook, and `detach_blueprint()` drops all Blueprint hooks before each map load so they are found again after it.
  - `block()` skips the original call: Blueprint functions in the `ProcessLocalScriptFunction` pre-callback, natives in a `ProcessEvent` pre-callback. A native called straight from Blueprint bytecode can't be skipped (ADR 0002).
- **Native detours:** where the game calls a function straight from C++ so no UFunction hook sees it, a system can detour the code itself with PolyHook (`game/maintenance/BrushWashHook` on `ApplyBrushWashes`). The detour checks the function's first bytes against the shipping exe before hooking, so another game build only loses that one feature.
- **`HookProbe`:** with `[Debug] LogMoney=on`, logs every wallet change and customer payout with its values.
- **`Log`:** the `[GSSCoop/<subsystem>]` logging prefix. `trace(part, ...)` only formats when that extra-logging part is on, and `log_on(part)` guards costly arguments. Every line also goes to this instance's own file, `Mods/GSSCoop/logs/gsscoop-<GSSCOOP_ROLE or pid>-<start time>.log`, since two instances share `UE4SS.log` and it starts over on every launch.
- **`EntityRegistry`:** maps host net ids to local actors (`docs/protocol.md`, "Entities").
  - The host registers the shared station actors (shelves, pumps, registers, bins) at session start, sends a snapshot to each joining client, and broadcasts later additions and removals.
  - Every 2 s the host drops dead actors, then rescans those classes, so actors that stream in with an upgrade, or come back with their sublevel, get a fresh id. Pending-kill actors are skipped.
  - The client resolves ids by object path or by class and position, holds weak references, and retries unresolved ones every 2 s.
- **`Prop`, `ArrayLayout`, `LayoutTable`:** property access by name with the property cached per class (through a weak pointer) and its size checked against the C++ type. `ArrayLayout` also checks an array's stride and entry fields against `FArrayProperty`. A property that doesn't check out logs one `[layout]` warning and reads as empty. Each system lists its properties in a table and calls `check_layout` at session start; a failure logs one error naming the feature and turns that system off. `core/Layout` builds the problem text.
- **`CachedObject`, `SingletonCache`:** a weakly held object with a search timer, and the one live object of a class.
- **`FunctionCall`:** calls a UFunction through `ProcessEvent` with parameters set and read by name, for plain-data parameters. The function and its parameter offsets are cached per class and name, checked through weak pointers on every use (a streamed sublevel can free a Blueprint class), and the cache is dropped before each map load.
- **`PropertyText`:** a property's value as export text and back (`ExportTextItem` / `ImportText`), a function's parameters, and `ParmsBlock`, a `ProcessEvent` parameter block whose parameters are constructed and destroyed properly.
- **`MaterialOverrides`:** reads every colour and scalar override of a dynamic material instance and sets them on another (car paint, register dirt).
- **`ActorRead`:** small actor reads shared by the registry and the customer code: handle, class path, location, pose, and whether an actor is live or hidden.
- **`ReplicaSpawn`:** shared by the replica classes: loads a class on demand (`LoadClassAsset_Blocking`; a class that fails is not tried again until the next map), spawns it deferred with `AutoPossessAI` disabled, and teleports actors (`ActorPlacement` only when the pose changed, and every 0.5 s anyway).
- **`ScriptDump`:** a research aid. It logs a Blueprint function's bytecode with the properties and functions it refers to, which shows what a check reads when no trace can (casts and field reads aren't calls).

#### `game/items/`
- **`ItemShare`:** shop products in hand, dropped and thrown (`docs/systems/interaction.md`). Reports what the local player does with them (the host to its `ItemTable`, a client to the host), streams the pose of every item this machine moves at 20 Hz, and applies other players' items. The host names new items; a client asks with `ItemAnnounce` and a token. Post hooks on `Product:GetAllowInteraction` and `Item:CanBeInteractable` refuse a product another player holds. `ItemReceive.cpp` holds its message handlers. `[Sharing] ShareItems`.
- **`HeldItems`:** the items this machine moves. Polls the local pawn's `HandleActor` every frame for pickups and releases, watches released items until they rest, and remembers where a clicked product lay (pre hook on `Item:SimpleInteraction`) so other machines can use their copy from the save.
- **`ItemReplicas`:** this machine's actor per item id (its own, its save copy, or one spawned from the class), and the interpolated motion of items another player moves, with physics and collision off.
- **`ItemActors`:** the game calls: is it a shop product, what is in the hand, physics and collision, letting go of a held product, and finding a lying copy by class and position.

#### `game/mirror/`
- The generic pieces from `docs/systems/ADDING.md`: state and events that need no logic of their own are rows in `MirrorTables.cpp`, sent by table index (`docs/protocol.md`, "Mirrored values and forwarded calls").
- **`FieldMirror`:** the host reads each switched-on entry's properties as export text every period and broadcasts changes (`FieldValues`); joiners get all of them. Clients write them back and call the entry's update function. `[Sharing] CopyHostValues`.
- **`CallForward`:** hooks each listed function; the host sends a call's input arguments (`ForwardedCall`) and clients call the same function on their own object through `ProcessEvent`, optionally skipping their own calls of it. `[Sharing] RepeatHostEvents`.
- **`MirrorTargets`:** finding a table's object (a singleton by class through `SingletonCache`; an entity by net id), the once-per-entry problem log, and `ReplayScope`, which the tables' own hooks check so a replay is never forwarded or blocked.

#### `game/session/`
- **`NetStack`:** owns ENet, the Steam objects and the lobby, retries Steam until the game has it up, and picks the transport for a session (`[Connection] Method`). It also fills the handshake's game identity (Steam build id and installed DLCs). `stop()` also leaves the lobby; `stop_transports()` keeps a joined one between the save download and the join.
- **`WorldJoin`:** a client's way into the host's world: a fetch-only session downloads the host's save, then it opens the main menu if needed, has `ClientSaves` write the save, runs the menu's Continue and, once the world is loaded, hands the host back for a normal join (`[Sharing] LoadHostStation`). Once the host's save is written, any LoadMap that isn't the main menu counts as the join's load, so a Continue clicked by hand finishes the join; going back to the menu instead ends it. The map name comes from the LoadMap URL (`dllmain.cpp`).
- **`SaveShare`:** the host side: remembers the slot `GSSGameInstance:InitLoadGame` loads and when the world loaded, and reads the save to send. Before sending, it saves the world the way F5 does (`GameManagerLibrary:AutoSave`) and waits up to 5 s for the new file, so loose items are where they are now; joiners asking meanwhile share that save.
  - **Follow-up save:** the end of every game save (`GSSGameInstance_BP_C:OnSaveGameProgressUpdated_Event_0` with `SaveGameCompleted`) asks the systems what clients still hold (`SyncSystem::unsaved()`: carried pallets from `DeliveryShare`, items held or in the air from `ItemShare`). If anything, the host saves again the F5 way once clients' hands have been empty for 2 s (`core/session/SaveFollowUp`).

#### `game/players/`
- **`LocalPlayer`:** finds the local `PlayerController` (the one that owns a `Player`) and reads its pawn's transform.
- **`PuppetManager`:** spawns a character per remote player through `ReplicaSpawner`. `PuppetLooks` picks its class by player id from a short list of `Customer_NBM_*` classes, skipping any in the AI manager's NPC lists (`NBM_NormalCharactersToSpawn` and the rest) or that don't load, so a player never looks like a customer (`core::pick_puppet_look`). The puppet has no AI controller. Collision is off, its feet are matched to the player capsule, it turns with yaw only, and its walk animation follows the horizontal velocity written on its movement component, like customer replicas. Above 1.2 times the player's default `MaxWalkSpeed` it switches to the Run ground type (back below 1.1); while walking, the walk cycle's rate is scaled to the speed so the feet don't slide. It falls back to a scaled cube if the class can't be loaded.

#### `game/building/`
- **`BuildingShare`:** building upgrades and bought maps (`docs/systems/building.md`). On a client it blocks the tech tree's `TryToUnlockTechnology` and sends action 10 instead; the host checks and pays with the game's `CheckUnlockCost` and calls `SetActorLevel`. The host polls building levels, `UnlockedMaps` and the purchase sublevels and broadcasts changes, plus a snapshot to joiners. `BuildingFollow.cpp` is its client side: it applies them and reports purchases its own game made on screens without a hook (actions 11 and 12).
- **`WallPaintShare`, `WallPaintReceive`, `Walls`:** wall paint per wall side (`docs/systems/maintenance.md`). The host polls every `CustomizationHousePart`'s `DynamicMaterials` and sends changes as `WallPaint`; a client reports its own repaint as `WallPainted` and applies the host's with `LoadWallColor`. `core/sync/WallPaintSync` holds the change checks.
- **`PlacementShare`, `PlacementReceive`, `Placements`:** placed shelves and decorations (`docs/systems/building.md`). Both sides poll put-down `Shelf` and `DecorationBase` actors (ghosts and held pieces skipped); the host names them in `EntityRegistry` and sends `PieceSpawn`, `PieceMove` and `PieceGone`, and a client's own place, move or removal goes to the host as actions 130 to 132. `core/sync/PlacementSync` holds the matching.
- **`Buildings`:** the game state, its `Buildings` array, `CurrentActorLevel`, `SetActorLevel`, a tech node's building and target level, and the host's tech tree purchase.
- **`MapUnlocks`:** `UnlockedMaps` (read, and add a name through export text), the decoration camera for a map, `LoadDecorationLevel`, `UnloadCollidingLevels`, the toilet doors' map-unlocked event and the upgrade cameras' map names.
- **`LevelStreams`:** the world's `LevelStreamingDynamic` objects by short package name: their wanted loaded and visible state, and `SetShouldBeLoaded` / `SetShouldBeVisible`.

#### `game/customers/`
- **`CustomerShare`:** customer announcements (`docs/systems/customers.md`). The host hooks `AI_Human_C:StartAI` after it runs, reads the pawn, its car, their classes and transforms, and broadcasts `CustomerSpawn`; it scans existing customers at session start, sends them to joining players, polls weak references twice a second for `CustomerGone`, streams `AiTransforms` at up to 20 Hz while a client is connected (each pose only when it moved or its flags changed, or after a 1 s keepalive, through a per-entity `PoseGate`; a join resets them so the joiner gets everything), and polls each customer's task five times a second (`CustomerTaskRead`) to send `CustomerTask` on changes. Employees (`Employee_Base_C`) are never treated as customers. Clients keep the roster and hand the replicas to `CustomerReplicas`.
- **`VehicleStateShare`:** the host's customer cars' parked flag, lamps, alarm and hood on the clients' replicas (`VehicleState`). The calls on a car are in `CarControls`, which also keeps a parked replica inert. `ShareCustomers`.
- **`CustomerActors`:** finds the customer behind an AI controller (never an employee) and removes this game's own customers and their cars.
- **`customers/CustomerHits`:** a client's hit on a host customer's replica (`ReceiveAnyDamage`) is skipped and sent to the host as action 161 (`core/sync/CustomerHit`), which applies the damage to its own customer so the reaction reaches everyone.
- **`customers/WorkerShare`:** shares the host's worker pawns (`Employee_Base_C`). The host scans them, gives each an entity id and announces it with `WorkerSpawn` and `WorkerGone`, then streams poses as `AiTransforms` and animations as `CustomerAnim` and `CustomerMontage` (`CustomerShare` resolves worker ids through `also_animate`). A client pairs each worker with the frozen copy its own save created (`core/sync/WorkerPairing`: class, name, roster index, distance) and moves that copy, or spawns a controller-less replica through `WalkerReplicas`. A worker that is fired or gone is hidden if it was an own copy, and destroyed if it was a replica. Replicas have no controller and no `ShiftsManager` entry, so they run no jobs and pay no wages.
- **`customers/WorkerPlans*`:** lets a joined client hire and schedule workers through the host. The client blocks the PC's hire card, the schedule row's pickers, checkboxes, fire and pay buttons, resume and pay all, and asks the host with actions 140 (hire) and 141 (schedule). The host checks the request (`core/sync/WorkerPlanRules`), then runs the game's own `Clicked Employee` on its PC widget or the `ShiftsManager` natives, and broadcasts `WorkerRoster` when its `OwnedEmployees` changes. The client writes the roster into its own `UEmployeeShift` entries (adding one through `ShiftsManager:EmployeeHired` for a worker that has none, such as a replica), so its PC tabs and HUD list every host worker.
- **`customers/WorkerStats`, `mirror/WorkerLookup`:** worker energy: the host reads `AICharacterBase:GetEnergy` for every worker and sends changes as `WorkerEnergy` (`core/sync/WorkerEnergy` holds the rate limit), and a client applies the delta with `AddEnergy`. The other worker stats and the current shift are field mirror rows; `WorkerLookup` lets `FieldMirror` find workers by their `WorkerShare` id (`Target::Workers`), since they are not in `EntityRegistry`.
- **`WorkerFreeze`:** on a joined client, blocks the ubergraph of every employee job Blueprint and the wage natives, and stops each worker's AI brain once a second; the brains are restarted when the session ends (`docs/systems/workers.md`).
- **`ClientAuthority`:** the list of host-only functions that clients skip: customer spawning, hour and minute ticks of events that roll dice, trunk loot and exit points (every AI car on a client is a replica), and the fuel price board. Active while joined as a client with `[Sharing] ShareCustomers` on (the default), or always with `[Debug] AlwaysHideOwnCustomers`, decided by `core/sync/Authority`.
- **`QueueNotifications`:** on a client while it shows the host's customers, and on the host while clients may serve its customers (`ServeSharedCustomers`). Every half second it sets the HUD's "Customer at [CASH REGISTER] / [FUEL] xN" side notifications (`GSS_NotificationManager_WBP_C.Notifications`, `USideNotification:UpdateNotification`, which sets the amount and redraws it) to the number of host customers paying or fueling, creating or removing the line as needed. The game's own lines count only the local queues, which hold just the customer being served here, and the host's never drop for a customer a client checked out.
- **`ui/hud/SideNotifications`:** finding, creating and removing the HUD's side notification lines by `ENotificationType`, for `QueueNotifications` and `TankerHose` (the "Fuel delivery" line while a host tanker's hose is out).

#### `game/customers/replicas/`
- **`CustomerReplicas`:** the client's replica cars and walkers together. It removes this game's own customers, which would stand under the replicas, every second for the first 10 s and every 10 s after that: a client that joins as its world finishes loading (`LoadHostStation`) only gets the save's customers afterwards. It spawns at most 4 replicas a frame, cars first, so joining a busy station doesn't hitch. Replicas have no AI controller, so they are never removed.
- **`CarReplicas`:** client copies of the host's customer cars, used only while the client's own spawning is skipped. Turns off physics and `VehicleMovement`, paints it like the host's car (`CarPaint`), and teleports it to an interpolated host pose when that pose changes.
- **`WalkerReplicas`:** client copies of the host's customers. Character movement tick off; the frame velocity is written into `CharacterMovement.Velocity` so the animation Blueprint walks and idles (zero once when it stops); the anim flags and `MovementType` are checked every frame through cached field pointers (`AnimStateWriter`) and written only when they differ; hidden while the host hides the customer; plays the host's one-off animations.
- **`CustomerAnimState`:** the customer state the host copies for animation: whether it is attached to its car (the client seats the replica in the replica car), and montages (described on the host, played on the replica's same mesh).

#### `game/economy/`
- **`ClockShare`:** the host's game clock drives the session (`docs/systems/time.md`). The host broadcasts `TimeStruct` and the sky clock each game minute; clients snap to it when 2 or more minutes off.
- **`economy/StatsShare`, `StationCounters`:** station stats (`docs/systems/stats.md`). Both sides poll the station counters on `GSSGameState` and `EconomyTrackingSubsystem` twice a second; the host broadcasts them as `StationTotals`, a client sends its own game's changes as `StationChanges` and writes the host's values (`core/sync/StatsSync`). A client's own `StatKeeper:AddValue` calls are sent as `StatAdded` and repeated on the host, except those made inside host-side callers (checkout results, employees, toilets). `Wallet` puts the economy totals back if a wallet write with tracking off moved them.
- **`economy/PopularityShare`, `MoneyPopups`:** popularity a client's own player causes (`docs/systems/satisfaction.md`). A client post-hooks `GSSGameState:UpdateHappyAngry` and sends changes with a reason only its player causes (littering, a customer dying) as action 160 (`core/sync/PopularitySync`); the host applies them. Clients also set the HUD's `bIsHappy` from the values, since the mirror's redraw has no sign. `MoneyPopups` sends the host's `NPC_MONEY_WIDGET_C` values as `MoneyPopup`, and clients make the same widget.
- **`MoneyShare`:** the shared wallet (`docs/systems/money.md`). Clients send local wallet changes as deltas; the host applies them and broadcasts the balance. A client watches its wallet only once the session is active, and keeps a `MoneyState` it couldn't apply until the wallet reads. Uses `Wallet`, which reads and changes the local controller's `PlayerState` through `FunctionCall`, a `ProcessEvent` helper with named parameters.

#### `game/shop/`
- **`ShelfShare`:** shared shelf contents (`docs/systems/shop.md`). Polls registered shelves twice a second; clients send changes as deltas, and the host applies them with `AddProduct` / `RemoveProduct` and broadcasts the counts. Joining clients get every shelf's full contents, and everyone gets them for a shelf registered later.
- **`WarehouseShare`:** the shared warehouse (`docs/systems/orders.md`). Finds the warehouse inventory through a rack (`MagazineShelf_C.Inventory`), polls its slots twice a second, and syncs changes like `ShelfShare` (deltas to the host, counts back; a delta the host can't apply is answered with the host's count, sent once the inventory is found if it isn't yet). `RawTypes.h` holds the in-place engine layouts it and `ShelfShare` read (`TArray`, soft pointers).
- **`FuelTankShare`, `FuelTank`, `FuelValve`:** the shared station fuel tank (`docs/systems/fuel.md`). `FuelTank` reads and changes `CurrentFuelCapacity` on the local pawn's `ItemInventory`; `FuelTankShare` polls it twice a second, sends a client's changes as `TankDelta` and the host's level as `TankLevel`. `FuelValve` forwards a client's click on the tank's valve wheel to the host (action 14).
- **`customers/TrunkShare`, `TrunkContents`:** the host reads each car's trunk (`MaskBack` child actor: inventory, money, cards, lock) and sends `TrunkLoot`; a client writes it onto its replica, asks the host before its `OpenMask` pays (action 80), and reports lockpicking (action 81). `core/sync/TrunkSync` holds the change checks and the once-per-trunk grant.
- **`items/ToolCarry`, `ToolMeshes`:** each machine reports its own `HandleActor` tool's visible meshes (`ToolCarry`), and the others show plain mesh copies in the holder's right hand (`ToolHand` finds the hand bone), animated when skeletal. `core/sync/ToolSync` holds the change checks and `ToolHold` the hold table and use motions; `ToolBodyAnim` loops the employee sweep on a puppet using a broom.
- **`maintenance/LitterShare`, `LitterReceive`, `LitterActors`:** shared trash and dirt (`docs/systems/maintenance.md`). Once a second every `TrashItemBase` and `DirtyDecal` is scanned; the host names new pieces (`LitterSpawn`) and reports removed ones (`LitterGone`), a client pairs or spawns the host's pieces, asks the host to remove what it cleaned (action 40) and announces trash its own player made (`LitterAnnounce`). `core/sync/LitterSync` holds the pairing and change detection.
- **`events/EventShare`, `GameEvents`:** random world events (`docs/systems/events.md`). The host reads `AGSSGameState.ActiveEvents` and every `RuinSpawner`'s ruin once a second and sends `GameEvents` and `RuinState` on change; a client starts or ends the sandstorm event and spawns or removes ruins to match. `core/sync/EventSync` holds the change tracking and retry limits.
- **`maintenance/RegisterWearShare`, `CashWear`:** register wear (`docs/systems/maintenance.md`). Every machine polls its registers' durability 5 times a second; the host broadcasts `RegisterWear`, a client sends what its own scans and sponge changed as `RegisterWorn`, and the value is applied with a `DurabilityUpdate` redraw. Both messages carry the dirt overrides of the belt and scanner materials, which the game sets natively, so the receiver draws the same dirt. `core/sync/RegisterWearSync` holds the baselines and deltas.
- **`maintenance/CarWashShare`, `CarWashClient`, `CarWashParts`:** the car wash (`docs/systems/maintenance.md`). The host polls the pump pressure and each station's `CurrentVehicle` and sends `CarWashState` / `CarWashCar`; a client sends the pressure its own washing used (`CarWashUsed`), puts the host's replica car in its own station, and asks the host to finish a car it washed clean (action 101). `FinishCarWashGame` is blocked on clients and run once per car on the host. `core/sync/CarWashSync` holds the change checks.
- **`maintenance/GarageShare`, `GarageParts`:** garage repairs (`docs/systems/garage.md`). The host polls each repair car's parts and lift and sends `GarageCar`; a client sets its replica's parts to match, sends a part its player fixed (action 102) and its lift button presses (action 103), and moves its lift with the host's. `core/sync/GarageSync` holds the change checks and the client's fix detection.
- **`quests/UnlockShare`, `UnlockTags`:** the host's `ActionManagerSubsystem` unlock tags (gameplay and UI, red dots left out), polled once a second and sent as `UnlockTags`; a client sets the ones it has in another state. `core/sync/UnlockSync` holds the diff.
- **`maintenance/BinShare`, `BinReceive`, `TrashBins`, `Graffiti`:** the host's bin fill goes out as `BinState`; a client's throws into bins go to the host as `BinFill`, and emptying a bin asks the host first (action 100). Bin overlaps outside the local player's own throw are skipped, so copies placed by the sync aren't counted twice. `Graffiti` reads and applies a graffiti decal's look for `LitterSpawn`. `core/sync/BinSync` holds the change checks.
- **`shop/LotteryShare`, `LotteryMachine`:** the lottery machine (`docs/systems/machines.md`). Every button on a client's lottery screen is blocked and sent as action 150; the host runs the same button's handler on its own screen. The host polls its machine and screen and sends `LotteryScreen` on change; a client writes those values into its machine and redraws its screens and lights. `core/sync/LotterySync` decides what to redraw.
- **`quests/Quests`, `QuestShare`:** shared quest lines (`docs/systems/quests.md`). The host polls `UQuestSubsystem.ActiveQuestLines` and sends `QuestState`; a client blocks its own `FinishObjective`, reports its player objectives as `QuestReport`, follows the host's counts and finishes objectives to catch up, and strips paying reward actions from its objectives. `core/sync/QuestSync` holds the planning and report checks.
- **`quests/Mail`, `MailShare`:** mail read state. Both sides poll `AGSSGameState.QuestHistory`; the host keeps the station's read set (by mail class path) and sends it as `MailRead`, a client reports its own opens as `MailOpened`, and unread local entries in the set are marked opened and their notification removed. `core/sync/MailSync` holds the set logic.
- **`building/MapPurchases`, `BuildingBuy`:** a client's decoration and camper buy clicks are checked locally, skipped and sent to the host (actions 70 and 71), which checks, pays and unlocks through `BuildingShare::unlock_map`. `core/sync/MapPurchase` holds the checks and pending requests.
- **`building/ToggleShare`, `ToggleTable`:** doors, levers and switches (`docs/systems/world.md`). `ToggleTable` lists each kind with its state field and the function that flips it; `ToggleShare` forwards a client's click to the host (action 30), polls the host's states and sends changes as `WorldToggles`, and makes a client's actors match. `core/sync/ToggleSync` holds the change tracking and the retry timing.
- **`TankerHose`:** the host records each tanker's `UsePistol` target and pour sound and sends their state (`TankerHose`); a client replays `UsePistol` and the pour sound on its replica tanker. `core/sync/TankerHoseSync` holds the change tracking.
- **`FuelOrderForward`:** sends a client's own gas station fuel order to the host's pending fuel, and on the host pours a held order into the tank after 90 s without a tanker.
- **`delivery/`** (`DeliveryShare`, `TruckParts`, `OrderForward`, `OrderProbe`): shared products deliveries (`docs/systems/orders.md`). The host reports its truck's state and cargo (`DeliveryTruck`), relays door clicks and gives the pallet to the first player who asks (action 20), taking the goods off its truck. A client fills its replica crate with the granted cargo and replays the click so its game builds the pallet. `OrderForward` sends a client's own order to the host's pending order; `DeliveryQueue` puts the products truck or tanker into the host's `AIManager.ComingVehicles` for a client's order and watches it spawn. `DeliveryStatusShow` keeps one entry per host delivery vehicle in a client's own `ComingVehicles`, so its PC shows the delivery (`core/sync/DeliveryStatus` decides which); `ComingVehicles` holds the helpers that read and change that array. `OrderProbe` logs what a host order changes, `ComingVehicles` included, for the spawn research. `PalletCarry` reports the local player's carried pallet and shows other players' as a plain mesh on their character. Only the host credits a pallet's goods to the warehouse; the carrier's `WarehouseShare` is told to expect them and doesn't report them.
- **`StationLocks`:** one player per register, pump, car wash pistol and player-driven vehicle seat (Rudy; the F key press is blocked while someone else holds the seat, and a player who got in anyway is put out with `UnPossesPlayerVehicle`). Watches the register's `bMinigameActive` and the pump nozzle's `PistolUser` on registered stations, claims and releases them on the host, and blocks the stations' `SimpleInteraction` for other players. A player who learns it lost a race for a station it already started using ends that use (`give_up`); the host only puts a nozzle back, since cancelling its own checkout would touch the winner's customer.

#### `game/shop/checkout/`
- **`RemoteCheckout`:** a client serving the host's customers at its register. The host polls each register's `GetCurrentUser` and sends `CheckoutBasket` with that customer's products (its `ItemInventory`, else the register's `CashBasket` or `ProductsToScan`). On joining, the client clears its registers' queues, which its own removed customers left behind. The client gives the replica a `GoToCash_C` task (`GameplayStatics:SpawnObject`), puts the basket in its `ItemInventory`, and calls `AddToQueue` and `PutProductByCustomer` on its own register, so the game's click and checkout run unchanged. It blocks `AIHumanBase_BP_C:Task Result` on replicas and sends `CheckoutResult`; the host calls `OnFinishedTask` (payout and popularity) and `FinishBeginTask` on the real customer. When the host's task moves on, the client takes the replica out of the queue again.
  - `CheckoutHost` polls the registers, sends baskets and applies results, for registers and pumps. It also handles the Serve action: while a client's checkout of a host customer runs, the host sets that client's puppet as the customer's `Assistant` (`TaskBase:StartAssistant`), puts it back if the game clears it, and takes it off when the checkout stops without a result or the client leaves. `CheckoutClient` sends Serve when its register's minigame starts and stops on a staged customer, and `FuelClient` while its pump's nozzle is out. `CheckoutClient` owns the register hooks and the staged customers. `StagedCustomer` is one replica in one register's queue: staging it, keeping it at the head during a checkout, and taking it out. `RemoteCheckout` owns the blocked `Task Result`, which both clients report from.
  - `FuelClient` does the same at pumps, without a basket: the first host customer whose `TakeFuel_C` task aims at a pump (from `CustomerTasks`) gets a `TakeFuel_C` task and a place in that pump's queue here, its `Vehicle` is set to its replica car (the pump reaches the fuel cap through it), and the car is owned by the replica (the cap reaches the customer through it). It blocks the replica task's queue, movement and notification functions, never swaps customers while the nozzle is out, and sends `CheckoutResult` when the fill ends.
  - `StationUse` ends the local player's checkout, fill or held nozzle through the game's own controls (`CashShop:CancelMinigame`, `FuelMiniGame_C:StopFuel`, `FuelPistol_C:PutDownPistol`), with no result sent to the host. It is used when the host customer leaves mid-way and when a station lock is lost.
  - `StationQueue` holds the queue helpers both use: the station task, the head slot, leaving, and finding stations by native class.
- **`RegisterTotalsShare`, `CashTotals`:** register checkout totals (`docs/systems/shop.md`). The host polls each register's `TotalMinigame*` counters and `AverageTimes` and broadcasts `RegisterTotals`; a client reports what its own checkouts added as `RegisterCounted` and writes the host's totals back. `core/sync/RegisterTotalsSync` holds the baselines.
- **`CheckoutWatch`, `BeltCopies`, `WatchReads`:** watching other players' checkouts and fill-ups (`docs/systems/shop.md`, `fuel.md`). The player running a register (`bMinigameActive`) or a fill streams `CheckoutEvent`, `CheckoutItems` and `FuelProgress`; the host shows and relays them. `core/sync/CheckoutFeed` and `FuelFeed` turn readings into events, `CheckoutView` decides the copies and the name-tag line. Watchers spawn look-only copies of the products (no physics, collision or interaction) and never touch their own register's basket, money or stock. `PuppetManager::face()` turns the player's character to the station.
- **`CashRegister`:** in-place reads and writes on a register (`ACashShop`) and a customer's inventory, shared by the checkout classes: basket arrays, counters, the current user, the register lookup and a one-line state dump for logs.

#### `game/vehicles/`
- **`VehicleShare`, `PlayerVehicles`:** player-driven vehicles (`docs/systems/vehicles.md`). The game of the player driving Rudy simulates it; `VehicleShare` streams its pose, bucket arm, sand, fuel and overheat as `VehiclePose` while it moves and once when it stops (`core/sync/DriveOwner` decides when), and the host relays it. Other machines turn the vehicle's physics and movement off and place it from an interpolator until their own player gets in. The reset button is blocked while someone else drives or parks Rudy. `PlayerVehicles` holds the reads and calls. `LocalPlayer::character` gives the walking character while the local player drives, so `PlayerTransform` and the systems keep using the character. While another player drives, their puppet is hidden in the seat and the digger's own driver body is shown (`players/PuppetSeat`, through `PuppetManager::seat`).
- **`DuneShare`:** dune stages. A post hook on `Ruins:SetStageLevel` sends a dig to the host (`DuneStage`), which applies it and sends it on; dunes are tracked as `Ruins` entities.

#### `game/ui/`
- **`SessionUi`:** turns session events into toasts, and feeds `Overlay` and the ImGui panel (through `UiBridge`) every tick, from `core/UiState`.

#### `game/ui/hud/`
- **`Overlay`:** the co-op HUD on the game's canvas. It draws from a post hook on `GSS_NewHUD_BP_C:ReceiveDrawHUD` and hides while F1 or photo mode hides the game's HUD (`GSS_NewHud:ToggleHudWidgets`). Each frame it draws name tags, the status bar, toasts and the player list, in that order; with none of them to show it builds no canvas, so solo play costs next to nothing. Sizes are 1080p pixels scaled by `max(0.75, height / 1080)`.
- **`HudCanvas`:** the HUD's `DrawText`, `DrawRect`, `DrawLine`, `DrawTexture`, `GetTextSize`, `Project` and `Deproject`, called through `FunctionCall` (`docs/systems/ui.md`). Colours are picked as sRGB and converted to linear, since the canvas applies display gamma. Text sizes are cached across frames in `TextMetrics`.
- **`HudStyle`:** colours, player colours and ping quality. **`HudFrame`:** what the overlay draws, set once per tick by `SessionUi`.
- **`HudIcons`:** the icon PNGs in `Mods/GSSCoop/ui/`, imported once with `KismetRenderingLibrary:ImportFileAsTexture2D` and kept in the root set. Missing icons fall back to text or nothing.
- **`StatusBar`, `ToastStack`, `PlayerList`, `NameTags`:** one element each. Name tags fade and shrink with distance, and players out of view get a marker at the screen edge. The camera axes for that come from deprojecting the screen centre and two edges, as the HUD has no camera accessor.
- **`PauseGuard`:** while a session is up, undoes the world pause the ESC menu causes (post hook on `GSSPlayerCharacter:SetPauseMenu`, plus a per-tick check). The menu stays the game's own.
- **`MainMenuButtons`:** adds "Host co-op" and "Join co-op" (`MainButton_C` widgets) to the main menu under Load, each opening a choice in the same list (Steam or room code) plus an `EditableTextBox` for typing a code. It detects clicks with post hooks on the button's click and `OnPressedSelect` (mouse, Enter and gamepad), and runs the menu's own Continue to load the latest save. `MenuWidgets` holds the UMG helpers it calls through reflection.
- **`UiBridge`, `CoopPanel`:** the "Co-op" tab in the UE4SS window. The panel renders on the UE4SS GUI thread, so it only reads `UiBridge` snapshots and queues commands that the game thread applies.
- **`HostToolsPanel`, `HostToolsBridge`; `tools/HostTools` and the `*Tools` sets; `CoopTools.cpp`:** the "Host tools" tab, only with `[Debug] HostTools`. The panel reads a row snapshot and queues commands like `CoopPanel`; `HostTools::tick` runs them on the game thread through the existing sync paths (wallet, warehouse, tank, buildings, clock), so clients follow. `core/tools` holds the search, log and pins, and `platform/SaveBackups` the save folder copies behind the restore row.

### Other
- **`dllmain.cpp`:** the UE4SS entry (`start_mod`/`uninstall_mod`), keybinds, the EngineTick hook registration, and the Co-op tab. It owns the `UiBridge`, which outlives the panel and the controller.
- **`mod/tests/`:** one standalone test executable for every mod's pure code (GSSCoop core + net + ENet loopback, GSSTracer `TraceFilter` and `TraceText`), with no UE4SS. Run it with `scripts/build.ps1 -Tests`.

## Research tooling (not shipped)

### `mod/GSSTracer`: a function-call tracer (UE4SS C++)
- **What it hooks:**
  - **S:** Blueprint function bodies, via `ProcessLocalScriptFunction`. In 4.27, `ProcessInternal` funnels into it.
  - **N:** every native UFunction under `/Script/GSS2.`, via per-function hooks installed on first use.
  - **E:** other native functions called through ProcessEvent.
- **Filtering:** `TraceFilter` (pure, unit-tested) applies the include/exclude path filters, mutes functions above a calls-per-second limit, and mutes everything that fires during a baseline window except the `[Baseline] Keep` list.
- **Arguments:** for functions in `[Params] Functions`, `ParamText` prints each input parameter with `FProperty::ExportTextItem`. It reads the function's own frame: `Locals` for Blueprint bodies (by-ref values come from `OutParms`), the ProcessEvent parms for natives. If a native hook sees the caller's frame instead (`Node()` is not the function), it logs `(?)` rather than guess. Natives called from Blueprint scripts have been readable in practice.
- **Output:** an indented call tree plus a summary, written to `Mods/GSSTracer/traces/trace-<time>.log`.
- **Blueprint call lists:** `BytecodeDump` (Insert, or armed by `scripts/dump-game.ps1 -Full`) writes `Mods/GSSTracer/bytecode/<Class>.txt` for every loaded `/Game/` class. It finds the functions and properties each function refers to by matching pointers in its bytecode against every loaded `UFunction` and `FProperty`, plus the names after virtual-call opcodes.

### `scripts/launch-two.ps1` and `scripts/smoke-test.ps1`
- `launch-two.ps1` starts two windowed instances with `GSSCOOP_ROLE` set, side by side. With `-Auto` it also sets `GSSCOOP_AUTO`, and starts the client once the host's log says it is hosting.
- The client gets `-saveddirsuffix=Client`, so the game and the mod both use `%LOCALAPPDATA%\GSS2\Saved_Client` for it. A new folder starts as a copy of the host's `SaveGames` and `Config`. `-ClientSaves ''` shares the host's folder again.
- `smoke-test.ps1` runs `launch-two.ps1 -Auto`, waits for the client's `joined ... as player` line and the host's `player ... joined` line, prints both logs' errors, closes the games and exits 0 or 1. Log reading is in `scripts/lib/CoopLogs.ps1`.

### `scripts/new-system.ps1`
- Scaffolds a synced system from `docs/systems/ADDING.md`: the `core/sync/` class, its test, the `game/` share module and both CMake entries, then lists the manual steps. `-Remove` takes it out again.

### `scripts/check-hooks.ps1`
- Checks every game path in `mod/GSSCoop/src` and every `Class:Function` in `docs/systems/` against the object dumps and traces of the current build. Code misses fail; doc misses warn unless `-Strict`.

### `mod/CoopProbe` (Lua)
- Pawn logging and test spawns. The listen-server spike (Ctrl+F11, Shift+F11) is in `listen.lua`.
- Runs every UE4SS dumper with F11, or automatically when `scripts/dump-game.ps1` arms it.
- `uispike.lua` (off unless `UI_SPIKE` or `COOPPROBE_UISPIKE=1`): pause path, main menu widget tree, HUD drawing and menu button injection tests for `docs/systems/ui.md`.

## Invariants

- **UObjects are touched only on the game thread.** In practice that means inside the EngineTick hook (`CoopController::tick()`) or inside a `HookRegistry` callback, which runs within the game's own call.
- **The game thread never blocks on the network.**
  - The ENet thread never calls UE4SS or Unreal.
  - Keybind callbacks only set atomics.
  - The ImGui panel only reads `UiBridge` snapshots and queues commands.
  - Steam callbacks are queued and handled on the game thread.
- **Layering:** `core/`, `net/` and `platform/` never include UE4SS headers. Dependencies point `game → net → core`.
- **Weak references:** UObjects are held via `FWeakObjectPtr` and re-checked every use.
  - A map change silently invalidates puppets, and they respawn.
  - A map change during a session ends the session.
- **A client never keeps co-op saves.** `ClientSaves` (driven by `CoopController`) arms `SaveGuard` before a client connects (and refuses to join if the backup fails), restores and re-arms on leave, and restores for good in the LoadMap pre-hook, before the next world can read a save. The one exception is the load of the host's world it just wrote: that LoadMap skips the restore, and the saves stay guarded until the client leaves or loads another map. After every restore it reloads the game's slot list (`GameplayStatics:LoadGameFromSlot("SaveSlots")` into `GSSGameInstance.SaveSlots`), because the game reads `SaveSlots.sav` once at startup and Continue would otherwise ask for a file that was just moved aside.
- **Fail soft:** a missing class, function or mesh logs once and disables that one feature. Nothing asserts on game state.
- **Pinned ABI:** `external/RE-UE4SS` is pinned to the UE4SS release that is installed (v4.0.0). Never ship our own `UE4SS.dll`.

## Known limits (0.2.0-alpha)

- Both players must be on the same map (a save on `DemoMapka`); the client needs a save of its own for that map, which the host's save temporarily replaces.
- Building upgrades and bought sectors follow the host, but decoration and camper purchases are still bought in the client's own game and then reported, so two players buying the same thing at once can pay twice.
- Customers are the host's: clients show the host's customers and cars and serve them, but the price of a client's fuel fill still comes from the client's game. Tool effects and employees are still per player. Clients' saves are protected, but the host's save doesn't record anything co-op yet.
- Puppets don't animate holding or interacting. A product another player carries floats where their hand is.
