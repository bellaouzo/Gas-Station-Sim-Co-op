# Random world events: sandstorm, graffiti, tourist bus

> **Status:** syncing (sandstorm and its ruins implemented; graffiti decals go through the litter sync with the host's look and wall; nothing traced in game yet, see the open questions).
> **Sources:** `research/dumps/build-22000268-full/` (`CXXHeaderDump/GSS2.hpp`, `Event_*.hpp`, `DenisDecal.hpp`, `P_Sandstorm_BP.hpp`, `SandstormSpawner_BP.hpp`, `RuinSpawner_BP.hpp`; `bytecode/Event_*_C.txt`, `DenisDecal_C.txt`, `CustomizationHousePart_BP_C.txt`, `CameraSnapPoint_C.txt`, `P_Sandstorm_BP_C.txt`, `SandstormSpawner_BP_C.txt`, `GoToBusStop_C.txt`; `UE4SS_ObjectDump.txt`), `research/traces/2026-12-02_continue-from-menu.log` (events spawned at load), `quests.md`, `maintenance.md`, `rng.md`, `world.md`, `vehicles.md`.
> **Needed by:** the "Host-only random events" card; `rng.md` items 2, 3 and 8.

## Summary

The game's random events are `UGSSEvent` objects (outer: the player controller) that listen to the game clock and roll dice each minute. Since 2026-12-03 a client blocks the minute ticks of `Event_Bus_C`, `Event_Denis_C` and `Event_Sandstorm_C`, so only the host rolls them. This doc maps what each event changes so the host's result reaches clients:

- **Sandstorm:** the roll spawns a second event, `Event_SandstormSpawn_C`, which drives the storm and ends it. A client runs the host's copy of that event, and the host's ruins.
- **Graffiti:** the roll spawns the NPC Dennis, who sprays a `DenisDecal_C` on a wall. `DenisDecal_C` is an `ADirtyDecal`, so the litter sync (`game/maintenance/LitterShare`, `LitterSpawn` / `LitterGone`, clean action 40) carries the decals and their cleaning. `LitterSpawn` also carries the decal's look and its wall (`game/maintenance/Graffiti`, `maintenance.md` "Implemented: graffiti look"); this module adds nothing for them.
- **Tourist bus:** the roll queues the bus in `AIManager.ComingVehicles`. The bus, its driver and its tourists are host AI and already replicate as customers *(hypothesis, untested)*.

## Classes

| Class | Kind | Role |
|---|---|---|
| `UGSSEvent` (`/Script/GSS2.GSSEvent`) | native | Base event: `GSSEventTime` (0x48), `InitializeEvent(PC, EventTime)`, `TickObject`, `FinishEvent`, `GetCurrenTime` / `SetCurrenTime` |
| `FGSSEventTime` | struct 0x40 | `GSSEventClass` (0x0), `bIsEventEnabled` (0x8), `CurrentTime` (0xC), `MaxTime` (0x1C), `EventsProgress` (0x30) |
| `UGSSFunctionLibrary` | native | `SpawnEvent(PlayerController, GSSEventTime)`, `DespawnEvent`, `IsEventActive`, `GetEventFromClass` |
| `Event_BP_C` | BP | Parent of the Blueprint events |
| `Event_Sandstorm_C` | BP | Minute roll for a storm; checks `bSandstormCanActivate`, DLC and `IsGameplayStuffUnlocked`, then `SpawnEvent` with `Event_SandstormSpawn_C` |
| `Event_SandstormSpawn_C` | BP | The storm itself: `SandstormCurve`, `Time`, `Finish` (0xBC), `SandstormSpawners`. Enables the spawners, drives a material parameter from the curve on `TickObject`, ends on its own minute tick (`FinishEvent`, `OnSandstormEnded`, an achievement) |
| `SandstormSpawner_BP_C` | BP | Two placed in `GSS_Sandstorm` (`SandstormSpawner_BP_2`, `SandstormSpawner_BP2`). `EnableSandstorm(Enable)` spawns or removes the storm actor and pushes the sound mix |
| `P_Sandstorm_BP_C` | BP | The moving storm: particles, post process, path along `SandstormPath_C`. `SelectSandPiles` picks random entries of `GameplayStuffs` into `Ruins Spawner`, and the ubergraph calls `RuinSpawner:TrySpawnRuin` on them |
| `ARuinSpawner` / `RuinSpawner_BP_C` | native / BP | 14 placed in `Logic_Main` (`RuinSpawner_BP_2` .. `RuinSpawner_BP14_51`, stable paths). `RuinToSpawn`, `SpawnedRuin` (0x228), `TrySpawnRuin()`, `DestroyRuin(DestroyedActor)`. Saved by path (`FSavedSpawnedRuin`) |
| `Event_Denis_C` | BP | Minute roll for Dennis (`CalcTime`, `RandomIntegerInRange` over `GSSGameState.Houses`), `SpawnDenis` with `SpawnAIFromClass` and `DenisPaintingWallTask`, `ForceDenis` (`GlobalEventSubsystem.ForceSpawnDenis`) |
| `UDenisTask` | native | `FindWallToPaint`; spawns the decal *(hypothesis: no Blueprint spawns `DenisDecal_C`)* |
| `ADirtyDecal` / `DenisDecal_C`, `BikerDecals_C` | native / BP | The graffiti. `Wall_Colour` (0x250), `ArrayIndex` (0x264), `Fake` (0x270), `MaterialToSpawn`, `MaterialToSpawnStreamerMode`, `DenisDecal` (the material instance, 0x298), `DestroySelf`. `BikerDecals_C` is a child with no logic of its own |
| `ACustomizationHousePart` / `CustomizationHousePart_BP_C` | native / BP | A wall. `InteractableDecals` (0x2A0) lists its graffiti; `AddDecal(DennisDecal)` adds one and binds its `OnDestroyed` to `RemoveDestroyedDecals` |
| `CameraSnapPoint_C` | BP | The wall-painting view. Painting fades the decals in the wall's `InteractableDecals` through their material, then `K2_DestroyActor` and `GlobalEventSubsystem.OnDenisDecalPaintedOver(ParentWall)` |
| `Event_Bus_C` | BP | `SpawnBus`: minute roll; adds `AmericanBUS_BP_C` to `AIManager.ComingVehicles` |
| `GoToBusStop_C` | BP task | The bus driver's task: spawns tourists with `AIManager:SpawnAICharacter` and calls `StartAI` on them |

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `AGSSGameState.ActiveEvents` (0x9C0) | `TArray<UGSSEvent*>` | Running events | `SpawnEvent`, `FinishEvent` |
| `AGSSGameState.GSSEventsTime` (0x9D0) | `TArray<FGSSEventTime>` | Saved event timers | `SpawnEvent`, event ticks |
| `Event_SandstormSpawn_C.GSSEventTime` | `FGSSEventTime` | The storm's start and end clock *(hypothesis: `CurrentTime` is moved on by `UpdateTime` and compared with the clock)* | `InitializeEvent`, minute tick |
| `Event_SandstormSpawn_C.Finish` | bool | The storm is ending | minute tick |
| `ARuinSpawner.SpawnedRuin` | `ARuins*` | The ruin a storm left here | `TrySpawnRuin`, `DestroyRuin` (digging) |
| `DenisDecal_C` actors | actor | Graffiti: pose, decal component transform and `SortOrder`, `ArrayIndex`, `Wall_Colour` | Dennis sprays; cleaned or painted over |
| `ACustomizationHousePart.InteractableDecals` | `TArray<AInteractableDecal*>` | Graffiti per wall | `AddDecal`, decal destroyed |
| save `FSavedInteractableDecals` | struct | `SavedDefaultActor`, `DecalRelativeTransform`, `DecalArrayIndex`, `SortOrder`: what a decal needs to look the same | game save |
| `UAIManager.ComingVehicles` | `TArray<TSubclassOf<...>>` | The queued bus | `SpawnBus`, the spawn tick |

## Flow

Static unless a trace is named. No trace yet has a storm, Dennis or a bus; Joel's save has none of the three active.

1. **Load** (`2026-12-02_continue-from-menu.log` 2.636 and 6.814): the level calls `GSSFunctionLibrary:SpawnEvent` (N, on `Default__GSSFunctionLibrary`) once per saved event, which calls the event's `InitializeEvent` (S) and `GSSEvent:InitializeEvent` (N) at once. `Event_Denis_C:CalcTime` runs inside it. Clients load the same save, so both start with the same events.
2. **Minute:** `Event_Denis_C:OnGameTimeUpdated` (S) then `CalcTime` once per game minute (7.425, 8.426, ...). The bus and sandstorm events bind the same delegate.
3. **Sandstorm:** `Event_Sandstorm_C` rolls `RandomIntegerInRange`, checks `IsEventActive`, fills an `FGSSEventTime` (`GSSEventClass`, `CurrentTime`, `MaxTime`, `bIsEventEnabled`) and calls `SpawnEvent`. `Event_SandstormSpawn_C:InitializeEvent` finds the spawners in `GSSGameState.GameplayStuffs` and calls `EnableSandstorm(true)`, which spawns `P_Sandstorm_BP_C` and broadcasts `OnSandstormStarted`. `P_Sandstorm_BP_C` runs `SelectSandPiles` and `TrySpawnRuin` on the picked spawners. On a later minute the event sets `Finish`, calls `EnableSandstorm(false)`, broadcasts `OnSandstormEnded` and calls `FinishEvent`.
4. **Graffiti:** `Event_Denis_C` rolls a house and `SpawnDenis`; Dennis walks to a wall (`UDenisTask:FindWallToPaint`) and the decal is spawned. `DenisDecal_C:ReceiveBeginPlay` reads `ArrayIndex` (`Greater_IntInt`): a save sets it, a new decal rolls `RandomIntegerInRange` over `MaterialToSpawn` (or the streamer list) *(hypothesis from the save layout)*, loads the material asynchronously and builds `DenisDecal` from it with the wall colour. The wall's `AddDecal` lists it.
5. **Graffiti removed:** painting the wall (`CameraSnapPoint_C`) fades and destroys every decal the wall lists. Whether a broom or employee also cleans it is open (`maintenance.md`).
6. **Bus:** `Event_Bus_C:SpawnBus` adds the bus class to `ComingVehicles`; the next `AIManager:TrySpawnVehicle` spawns it with its driver, whose `StartAI` the customer sync sees. `GoToBusStop_C` spawns the tourists and calls `StartAI` on each.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `Event_Bus_C:OnGameTimeUpdated`, `Event_Denis_C:OnGameTimeUpdated`, `Event_Sandstorm_C:OnGameTimeUpdated` | pre (client) | Blocked (`ClientAuthority`): only the host rolls |
| `P_Sandstorm_BP_C:SelectSandPiles` | pre (client) | Blocked: the storm runs on the client, but its ruins come from the host. `RuinSpawner:TrySpawnRuin` is a native called from the storm's ubergraph, so its Blueprint caller is the place to block |
| `AGSSGameState.ActiveEvents` | poll (host, 1 s) | Running `Event_SandstormSpawn_C` and its `GSSEventTime` |
| `GSSFunctionLibrary:SpawnEvent` | call (client) | Start the host's storm with the local controller |
| `ARuinSpawner.SpawnedRuin` | poll (host, 1 s) | Which spawners hold a ruin |
| `RuinSpawner:TrySpawnRuin` | call (client) | Spawn the host's ruin on the same spawner |
| `DenisDecal_C` actors | litter sync | Spawn and removal go through `LitterShare` with every `ADirtyDecal` |
| `CustomizationHousePart:AddDecal` | call (client) | **Used:** lists a spawned copy on the wall nearest the host's (50 cm), so painting the wall removes it |
| `CameraSnapPoint_C` (painting a wall) | none | Runs locally. The decals it destroys are reported like any cleaning (action 40), so they go everywhere; the wall colour goes through the wall paint sync (`maintenance.md`) |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Whether and when a storm, Dennis or a bus comes | host | Minute ticks blocked |
| Storm running and ending | host | Spawn the host's `Event_SandstormSpawn_C`; end their copy when the host's ends |
| Which ruins appear | host | `SelectSandPiles` blocked; `TrySpawnRuin` on the host's spawners; remove ruins the host no longer has |
| Graffiti place, material and wall | host | The litter sync spawns a copy with the host's `ArrayIndex`, colour, actor scale (1, 3, 3 from `Decalspawn`), decal transform and sort order, and lists it on the wall |
| Cleaning or painting over graffiti | the cleaning player's machine, then the host | The litter sync's clean action (40) |
| Bus, driver and tourists | host (AI) | Replicas through the customer sync |

Generic pieces: neither table fits. `SpawnEvent` is static, its controller argument is the host's, and the storm's ruins are spawned actors, so this is a module.

## Sync design

| Message | Id | Dir | Fields |
|---|---|---|---|
| GameEvents | 160 | H to C | `RunningEvent[]`: class path, `current` and `max` (`EventClock`: i32 days, hours, minutes, f32 timeOfDay). The full list of mirrored running events; sent when the set of classes changes and to joiners |
| RuinState | 161 | H to C | u32[] spawner entity ids that hold a ruin; sent on change and to joiners |

### Implemented: sandstorm and ruins (`game/events/`)

- `core/sync/EventSync` (`EventHost`, `EventClient`, `RuinHost`, `RuinClient`); tests in `mod/tests/test_events.cpp`.
- `game/events/EventShare`: the host polls `ActiveEvents` and the ruin spawners (tracked in `EntityRegistry` as `RuinSpawner`) once a second. A client starts a missing host event with `SpawnEvent` (three tries at most per storm), ends its copy at once when the host's list drops a class it had (the client tracks the events it started for the host): it zeroes the copy's `CurrentTime` and `MaxTime` in any state, as Host tools' End does, calls `EnableSandstorm(false)` on the spawners still holding a storm and destroys every `P_Sandstorm_BP_C`. A copy running here that the host doesn't list is ended the same way. If the event or a storm actor is still here 20 s later, it calls `GSSEvent:FinishEvent` and removes the storm again. In the 2026-12-04 tests the storm reached its end time on both machines about 6 s in, so the client copy was already ending (`Finish` set) when the host's list dropped it and was never zeroed; the 20 s fallback then ran `EnableSandstorm(false)` twice and the storm actor stayed, so it is now destroyed directly. It calls `TrySpawnRuin` (three tries) and destroys ruins the host lacks.
- Runs with `[Sharing] ShareCustomers`, the setting that also blocks the clients' own rolls.

## Randomness

- `Event_Sandstorm_C:ExecuteUbergraph_Event_Sandstorm`, `Event_Denis_C:ExecuteUbergraph_Event_Denis`, `Event_Bus_C:SpawnBus`: `RandomIntegerInRange`; blocked on clients.
- `P_Sandstorm_BP_C:SelectSandPiles` and its ubergraph: `RandomIntegerInRange`; blocked on clients, result sent as `RuinState`.
- `DenisDecal_C:ExecuteUbergraph_DenisDecal`: material pick, kept in `ArrayIndex` (saved as `DecalArrayIndex`). A copy the litter sync spawns gets the host's `ArrayIndex` before BeginPlay, so it doesn't roll.
- `GoToBusStop_C:ExecuteUbergraph_GoToBusStop`: tourist count; host AI only.
- `RuinSpawner:TrySpawnRuin` (native) may roll too *(hypothesis)*; the client logs when it spawns nothing.

## Open questions / next traces

- [ ] **Storm on a client:** does `SpawnEvent` with the client's controller and the host's `FGSSEventTime` show the storm, and does the client's copy end within a game minute of the host's? Log lines: `started the host's Event_SandstormSpawn_C` and `host's Event_SandstormSpawn_C ended`. If the storm never shows, trace the host's `Event_SandstormSpawn_C:InitializeEvent` with `[Params]` on it and `SandstormSpawner_BP_C:EnableSandstorm`.
- [ ] **What ends the storm:** the client's ending relies on zeroing `CurrentTime` and `MaxTime` *(hypothesis: the minute tick compares them with the clock with `LessEqual_IntInt`)*. A host trace of a whole storm with `GSSEvent:SetCurrenTime` and `GSSEvent:FinishEvent` settles it.
- [ ] **TrySpawnRuin:** does it always spawn on an empty spawner? Log line on the client: `TrySpawnRuin made none`.
- [x] **Graffiti look through the litter sync:** done (`maintenance.md`, "Implemented: graffiti look"). Still to check in game: the client copy shows the same tag at the same size as the host's (the host's `graffiti look: material N, ..., scale (...)` against the client's `graffiti N made here, scale (...)`), and painting the wall on either machine clears it on both. If the copy's material differs, `DenisDecal_C:ReceiveBeginPlay` rolls even with `ArrayIndex` set; trace it with `[Params]` on `KismetMathLibrary:RandomIntegerInRange`.
- [ ] **What `Fake` marks:** a fake decal is not reported as cleaned by a client, on the guess that it removes itself (`DestroySelf`, the timer in its ubergraph). A host trace of Dennis spraying with `DenisDecal_C:DestroySelf` and `DenisDecal_C:ReceiveBeginPlay` settles it.
- [ ] **Dennis himself:** spawned with `SpawnAIFromClass`; whether `StartAI` runs for him, so the customer sync shows him on clients, is unknown. Graffiti appears either way.
- [ ] **Broom and employees on graffiti:** `maintenance.md` leaves open whether anything but painting removes it.
- [ ] **Bus:** check that the bus, its driver and the tourists appear on a client (`host customer N (AmericanBUS...)` in the client log) and that no second bus comes.
- [x] **Wall paint:** the colour and durability now follow the host (`maintenance.md`, "Implemented: wall paint"). `GlobalEventSubsystem.OnDenisDecalPaintedOver` still fires only on the painter's machine.
- [ ] `Event_Elvis_C` (Halloween) still runs on every machine; it spawns at a set time, so a client may show its own Elvis next to the host's replica *(hypothesis)*.

## Sources

- Headers: `research/dumps/build-22000268-full/CXXHeaderDump/GSS2.hpp` (`UGSSEvent`, `FGSSEventTime`, `UGSSFunctionLibrary`, `ARuinSpawner`, `ADirtyDecal`, `AInteractableDecal`, `ACustomizationHousePart`, `UGlobalEventSubsystem`, `FSavedInteractableDecals`, `FSavedDefaultActor`), `Engine.hpp` (`UDecalComponent`), and the `Event_*`, `DenisDecal`, `P_Sandstorm_BP`, `SandstormSpawner_BP`, `RuinSpawner_BP` headers.
- Bytecode: `Event_Bus_C`, `Event_Denis_C`, `Event_Sandstorm_C`, `Event_SandstormSpawn_C`, `Event_BP_C`, `SandstormSpawner_BP_C`, `P_Sandstorm_BP_C`, `RuinSpawner_BP_C`, `DenisDecal_C`, `BikerDecals_C`, `CustomizationHousePart_BP_C`, `CameraSnapPoint_C`, `GoToBusStop_C`, `Employee_Cleaning_C`.
- Object dump: the two `SandstormSpawner_BP_C` in `GSS_Sandstorm`, 14 `RuinSpawner_BP_C` in `Logic_Main`, events outered to `GSSPlayerController_BP_C`.
- Trace: `research/traces/2026-12-02_continue-from-menu.log` (event spawns at load, Denis minute ticks).
