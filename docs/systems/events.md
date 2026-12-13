# Random world events: sandstorm, graffiti, tourist bus

> **Status:** syncing (sandstorm and its ruins implemented; graffiti decals go through the litter sync with the host's look and wall; Dennis himself shows on clients as a replica; nothing traced in game yet, see the open questions).
> **Sources:** `research/dumps/build-22000268-full/` (`CXXHeaderDump/GSS2.hpp`, `Event_*.hpp`, `DenisDecal.hpp`, `P_Sandstorm_BP.hpp`, `SandstormSpawner_BP.hpp`, `RuinSpawner_BP.hpp`; `bytecode/Event_*_C.txt`, `DenisDecal_C.txt`, `CustomizationHousePart_BP_C.txt`, `CameraSnapPoint_C.txt`, `P_Sandstorm_BP_C.txt`, `SandstormSpawner_BP_C.txt`, `GoToBusStop_C.txt`; `UE4SS_ObjectDump.txt`), assets the dump never loaded, read from the pak with `kdis.py` (`Event_Denis`, `Customer_Denis`, `AI_Denis`, `BT_Denis`, `Denis_PaitingWall`, `Dennis_Animbp`, `DenisDetroyer`, `StinkBomb_bp`, `Prolog_DenninsSpraying_01_Montage`), `research/traces/2026-12-02_continue-from-menu.log` (events spawned at load), `2026-12-01_patience-unserved.log` (215.006, a save), `quests.md`, `maintenance.md`, `rng.md`, `world.md`, `vehicles.md`.
> **Needed by:** the "Host-only random events" card; `rng.md` items 2, 3 and 8.

## Summary

The game's random events are `UGSSEvent` objects (outer: the player controller) that listen to the game clock and roll dice each minute. Since 2026-12-03 a client blocks the minute ticks of `Event_Bus_C`, `Event_Denis_C` and `Event_Sandstorm_C`, so only the host rolls them. This doc maps what each event changes so the host's result reaches clients:

- **Sandstorm:** the roll spawns a second event, `Event_SandstormSpawn_C`, which drives the storm and ends it. A client runs the host's copy of that event, and the host's ruins.
- **Graffiti:** the roll spawns the NPC Dennis, who sprays a `DenisDecal_C` on a wall. `DenisDecal_C` is an `ADirtyDecal`, so the litter sync (`game/maintenance/LitterShare`, `LitterSpawn` / `LitterGone`, clean action 40) carries the decals and their cleaning. `LitterSpawn` also carries the decal's look and its wall (`game/maintenance/Graffiti`, `maintenance.md` "Implemented: graffiti look"). Dennis himself only ran on the host; now a client shows a replica of him that walks, sprays and leaves like the host's (`game/events/DennisShare`, "Implemented: Dennis on clients").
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
| `Event_Denis_C` | BP | Minute roll for Dennis (`CalcTime`; when due, the next visit is set 2 to 3 days ahead with `RandomIntegerInRange(2, 3)`), `SpawnDenis` (checks `GSSGameState.bDennisCanActivate`), `ForceDenis` (bound to `GlobalEventSubsystem.ForceSpawnDenis`, skips that check). Both take the first `DenisHome_C` in `GSSGameState.Houses`, load `DenisClass` (`Customer_Denis_C`) and `DenisPaintingWallTask` (`Denis_PaitingWall_C`), destroy any Dennis already in `GSSGameState.Pawns` (`IsDennisClass_Helper`, not tagged `RV`), `SpawnAIFromClass` with `BT_Denis` at the home's arrow + 200 cm up, set `Home`, add three paint tasks and `GoToHome_C` to `TaskList`, then broadcast `OnDenisSpawned` |
| `Customer_Denis_C` | BP | Dennis's pawn, child of `AIHumanBase_BP_C`. `IsDennisClass_Helper` returns true. `ReceiveBeginPlay` plays a 2D laugh. `ReceiveTick` calls `TryThrowBomb`: when player 0 is within 4 m (`GetDistanceTo`, 400), he isn't in a hit react (`isHitReact`), his velocity is zero and `bIsBoombCooldown` is clear, it calls `ThrowBomb`, which plays `Prolog_DenninsStinkBombThrow_Montage` (rate 1.2) unless any montage is playing and then sets `bIsBoombCooldown`. The montage's completed or interrupted callback clears it 5 s later (`AlllowBombThrow`). `ReceiveAnyDamage` (its own override, not the customers') plays a hit-react montage and line; at `CurrentHealth` <= 0 it grants `GSS_ACH_25_DENNIS`, puts `GoToHome_C` next in `TaskList` and ends the current task. `DenisSounds(NewSound, CanInterrupt?)` plays a line on the pawn's `Sound` component. `SetupForRV` tags him `RV` |
| `AI_Denis_C` | BP | His controller, child of the native `CharacterController` (not `AI_Human_C`, so the customer sync's `StartAI` hook never sees him). `ReceivePossess`: with `FirstDenis` unlocked, `RunBehaviorTree` after 2 s and `InitiativeTask`; before that he peeks (`isPeaking`) until player 0 is within 4 m |
| `Denis_PaitingWall_C` | BP, `UDenisTask` | One wall: `InitializeTask` picks a wall (`FindWallToPaint`) into `TargetActor` and walks there (`GSSWayPoint:SetWayPoint`); `FinishBeginTask` starts `Prolog_DenninsSpraying_01_Montage` with the Play Montage node, a dialog anim (`RandomIntegerInRange(5, 6)`) and a laugh (`Dennis_Animbp_C:PlaySound`). Its montage callbacks call `Decalspawn(TargetActor, Fake)`, the Blueprint that spawns the `DenisDecal_C` (deferred, `Fake` and `Wall_Colour` set first) and calls the wall's `AddDecal`, then `StopSprayingMontage` and `FinishEndTask` |
| `Dennis_Animbp_C` | anim BP | `BlueprintUpdateAnimation` copies `AiMovementState` (`GetMoveStatus`, 3 = moving) and `Speed` from the AI controller, and skips both when there is none. Montage notifies `SpawnSpray` / `DespawnSpray` attach and remove `P_SpraySmoke`, `SprayCanOn` / `Off` show the can, `BombSpawn` attaches a `StinkBomb_Fake_C` to `hand_L_socket` and says a line; `bombThrow` removes it and spawns a `StinkBomb_bp_C` at the socket, pushed down, so it drops at his feet. `PlaySound(NewSound, CanInterrupt?)` |
| `DenisDetroyer_C` | BP | A box that calls `DestroySelf` on an overlapping `Customer_Denis_C`. His capsule only makes overlaps once he is beaten |
| `StinkBomb_bp_C` | BP | A physics bottle; 1 s after it spawns the cloud starts and its sphere grows from 60 to 230 cm over 1.5 s. Begin overlap with any `GSSPlayerCharacter` sets its `MaxWalkSpeed` to 100 and `PlayerAnimInstance:SetStinkbomb(true)`; end overlap undoes it, and 3.7 s on the sphere goes off and player 0 gets 600 back. Remote players' puppets are NPC classes, so only the local player is ever slowed. Local only, no saved state |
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
| `Customer_Denis_C` actor | actor | Dennis: pose, montages, voice lines, `TaskList`, `TargetActor` (the wall), `CurrentHealth` (0x638) | `SpawnDenis`, his tasks, hits, `DestroySelf` at home |
| `Event_Denis_C.GSSEventTime.CurrentTime` | `FTimeStruct` | When he comes next | each visit |

## Flow

Static unless a trace is named. No trace yet has a storm, Dennis or a bus; Joel's save has none of the three active.

1. **Load** (`2026-12-02_continue-from-menu.log` 2.636 and 6.814): the level calls `GSSFunctionLibrary:SpawnEvent` (N, on `Default__GSSFunctionLibrary`) once per saved event, which calls the event's `InitializeEvent` (S) and `GSSEvent:InitializeEvent` (N) at once. `Event_Denis_C:CalcTime` runs inside it. Clients load the same save, so both start with the same events.
2. **Minute:** `Event_Denis_C:OnGameTimeUpdated` (S) then `CalcTime` once per game minute (7.425, 8.426, ...). The bus and sandstorm events bind the same delegate.
3. **Sandstorm:** `Event_Sandstorm_C` rolls `RandomIntegerInRange`, checks `IsEventActive`, fills an `FGSSEventTime` (`GSSEventClass`, `CurrentTime`, `MaxTime`, `bIsEventEnabled`) and calls `SpawnEvent`. `Event_SandstormSpawn_C:InitializeEvent` finds the spawners in `GSSGameState.GameplayStuffs` and calls `EnableSandstorm(true)`, which spawns `P_Sandstorm_BP_C` and broadcasts `OnSandstormStarted`. `P_Sandstorm_BP_C` runs `SelectSandPiles` and `TrySpawnRuin` on the picked spawners. On a later minute the event sets `Finish`, calls `EnableSandstorm(false)`, broadcasts `OnSandstormEnded` and calls `FinishEvent`.
4. **Graffiti:** `Event_Denis_C`'s minute tick finds the visit due (`CalcTime`), sets the next one 2 to 3 days on and calls `SpawnDenis` (static, `Event_Denis` bytecode). Dennis appears at his house, and each `Denis_PaitingWall_C` walks him to a wall, plays the spray montage and spawns the decal from its montage callbacks (`Decalspawn`, a fake one first, then the real one). After three walls `GoToHome_C` walks him home, where he is destroyed. A save skips him: it calls `IsDennisClass_Helper` on every AI human (`2026-12-01_patience-unserved.log` 215.006), and his returns true *(hypothesis: the native save leaves out the pawns that answer true; no trace has him on the map during a save)*. `DenisDecal_C:ReceiveBeginPlay` reads `ArrayIndex` (`Greater_IntInt`): a save sets it, a new decal rolls `RandomIntegerInRange` over `MaterialToSpawn` (or the streamer list) *(hypothesis from the save layout)*, loads the material asynchronously and builds `DenisDecal` from it with the wall colour. The wall's `AddDecal` lists it.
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
| `Event_Denis_C:SpawnDenis`, `Event_Denis_C:ForceDenis` | pre (client) | **Used:** blocked while showing the host's Dennis, so a client never sends its own |
| `Customer_Denis_C` pawns | poll (host, 1 s) | **Used:** `FindAllOf`, live, not tagged `RV`, not a customer of the customer sync |
| `PlayMontageCallbackProxy:CreateProxyObjectForPlayMontage`, `AnimInstance:Montage_Play` | post (host) | **Used** through `CustomerShare`: Dennis's spray, bomb and hit-react montages go out as `CustomerMontage` under his id |
| `Customer_Denis_C:DenisSounds`, `Dennis_Animbp_C:PlaySound` | post (host) | **Used:** his voice lines, sent as `DennisSound` |
| `Customer_Denis_C:TryThrowBomb` | pre (client) | **Used:** blocked on the replica; the host's bomb montage arrives instead |
| `Customer_Denis_C:ThrowBomb` | call (host) | **Used:** the throw at a client's player, with `TryThrowBomb`'s checks made against that player's puppet |
| `Customer_Denis_C:ReceiveAnyDamage` | pre (client) | **Used:** blocked on the replica; the hit goes to the host (action 162) |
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
| Dennis coming, his walls, his tasks and leaving | host | `SpawnDenis` / `ForceDenis` blocked; a replica with no AI follows the host's pose, montages and lines |
| Stink bomb at a player | host: the game's check at player 0, the mod's at each client's puppet | `TryThrowBomb` blocked on the replica; the host's throw montage plays on it, and its notify drops a local bomb that slows the player standing in it |
| A client's player hitting Dennis | host | The replica's `ReceiveAnyDamage` is skipped and action 162 applies the damage to the host's Dennis |

Generic pieces: neither table fits. `SpawnEvent` is static, its controller argument is the host's, and the storm's ruins are spawned actors, so this is a module.

## Sync design

| Message | Id | Dir | Fields |
|---|---|---|---|
| GameEvents | 160 | H to C | `RunningEvent[]`: class path, `current` and `max` (`EventClock`: i32 days, hours, minutes, f32 timeOfDay). The full list of mirrored running events; sent when the set of classes changes and to joiners |
| RuinState | 161 | H to C | u32[] spawner entity ids that hold a ruin; sent on change and to joiners |
| DennisSpawn | 162 | H to C | u32 id, str pawn class, vec3 pos, rot3 rot; when he appears and to joiners. Poses follow as `AiTransforms`, montages as `CustomerMontage` under the id |
| DennisGone | 163 | H to C | u32 id |
| DennisSound | 164 | H to C | u32 id, str sound path, bool interrupt, bool onPawn (`DenisSounds` on the pawn, else the anim BP's `PlaySound`) |
| action 162 HitDennis | 162 | C to H | entity: his id; f32 damage, as HitCustomer |

### Implemented: sandstorm and ruins (`game/events/`)

- `core/sync/EventSync` (`EventHost`, `EventClient`, `RuinHost`, `RuinClient`); tests in `mod/tests/test_events.cpp`.
- `game/events/EventShare`: the host polls `ActiveEvents` and the ruin spawners (tracked in `EntityRegistry` as `RuinSpawner`) once a second. A client starts a missing host event with `SpawnEvent` (three tries at most per storm), ends its copy at once when the host's list drops a class it had (the client tracks the events it started for the host): it zeroes the copy's `CurrentTime` and `MaxTime` in any state, as Host tools' End does, calls `EnableSandstorm(false)` on the spawners still holding a storm and destroys every `P_Sandstorm_BP_C`. A copy running here that the host doesn't list is ended the same way. If the event or a storm actor is still here 20 s later, it calls `GSSEvent:FinishEvent` and removes the storm again. In the 2026-12-04 tests the storm reached its end time on both machines about 6 s in, so the client copy was already ending (`Finish` set) when the host's list dropped it and was never zeroed; the 20 s fallback then ran `EnableSandstorm(false)` twice and the storm actor stayed, so it is now destroyed directly. It calls `TrySpawnRuin` (three tries) and destroys ruins the host lacks.
- Runs with `[Sharing] ShareCustomers`, the setting that also blocks the clients' own rolls.

### Implemented: Dennis on clients (`game/events/DennisShare`, `DennisClient`, `DennisActors`)

- `core/sync/DennisSync` (`DennisRoster`, `DennisGait`, `DennisArrival`, `DennisLines`, action 162); tests in `mod/tests/test_dennis.cpp`.
- **Host:** once a second `FindAllOf(Customer_Denis_C)`; a new pawn gets an entity id and `DennisSpawn`, a gone one `DennisGone`. A destroyed Dennis is pending kill until garbage collection (up to about a minute): `FindAllOf` still lists him but his weak pointer is already null, so the scan skips pending-kill pawns, and a pawn that left stays gone while any scan still finds it (`DennisRoster::seen`). Before this a leaving Dennis was announced again with a new id every second until collected. Poses go out like the workers' (`AiTransforms`, hidden flag and `MovementType`). `CustomerShare::also_animate` resolves his id too, so his montages go out as `CustomerMontage`. `DenisSounds` and `PlaySound` go out as `DennisSound`, never for a pawn being destroyed. `ReceiveBeginPlay` laughs through `GameplayStatics:SpawnSound2D` before the scan has his id, so a post hook on it (caller `Customer_Denis_C`) keeps the laugh and the scan sends it as a `DennisSound` with the next new Dennis, within 2.5 s. Action 162 calls `GameplayStatics:ApplyDamage` on him.
- **Client:** `SpawnDenis` and `ForceDenis` are blocked while it shows the host's customers. The replica is a `Customer_Denis_C` spawned through `WalkerReplicas` with `AutoPossessAI` off, so no `AI_Denis_C`, no tasks and no `Decalspawn`: the graffiti still come only from the litter sync. His montage's own notifies make the spray smoke, the can and the spray sounds on the replica. `Dennis_Animbp_C` reads `Speed` and `AiMovementState` only from an AI controller, so `DennisGait` writes them every frame from the replica's speed (moving at 20 cm/s and up, held 0.3 s through a dip). `TryThrowBomb` and `ReceiveAnyDamage` are blocked on the replica; a hit goes to the host at most every 0.25 s. The replica's own `DenisSounds` and `PlaySound` (its montage notifies) are blocked, so only the host's lines play, and its `ReceiveBeginPlay` laugh is stopped while replicas spawn (`SpawnSound2D` post hook, `Stop` on the returned component): a replica made for a joiner or after a respawn stays quiet. A line that comes before the replica is spawned waits up to 3 s for it. A `DennisSpawn` for an id that already left is ignored. Every 5 s a `Customer_Denis_C` with a controller that isn't the replica (and isn't tagged `RV`) is removed with `DestroySelf`.
- **Stink bomb:** the game only throws at player 0, so on the host it never aims at a client. Ten times a second the host makes `TryThrowBomb`'s check for each of its Dennises against each client's puppet (`dennis_bomb_target`: within 400 cm, his velocity zero, no cooldown, no hit react, the nearest player first) and calls `ThrowBomb`. The game's own throw then runs as usual: the montage goes out as `CustomerMontage`, and on every machine its `bombThrow` notify drops a `StinkBomb_bp_C` at Dennis's feet that slows only the local player, if they stand in it. No new message: the bomb is local on each machine, as it already was for throws at the host. `ThrowBomb` skips a throw while another montage plays; only a throw that started (cooldown now set) is logged.
- **Saves and session end:** the game never saves a Dennis (see Flow 4), and the replica is destroyed when the session stops (`WalkerReplicas::clear`), like the workers' and customers' replicas. A client's own saves are set aside anyway (`save.md`).
- **Host tools:** Customers & events, "Send Dennis" calls `Event_Denis_C:ForceDenis`.
- Log lines: host `Dennis N came (Customer_Denis_C), shown on clients`, `Dennis N left`, `player P hit Dennis N (D damage)`, `Dennis N threw a stink bomb at player P`; client `host's Dennis N (Customer_Denis_C) arrived, showing him`, `host's Dennis N left; replica removed`, `hit Dennis N (D damage); the host's Dennis reacts`, `removed this game's own Dennis; the host's is shown`, `this game's own Dennis was skipped; the host's is shown`.

## Randomness

- `Event_Sandstorm_C:ExecuteUbergraph_Event_Sandstorm`, `Event_Denis_C:ExecuteUbergraph_Event_Denis`, `Event_Bus_C:SpawnBus`: `RandomIntegerInRange`; blocked on clients.
- `P_Sandstorm_BP_C:SelectSandPiles` and its ubergraph: `RandomIntegerInRange`; blocked on clients, result sent as `RuinState`.
- `Event_Denis_C:ExecuteUbergraph_Event_Denis`: the days to the next visit (`RandomIntegerInRange(2, 3)`); host only, the client's tick is blocked.
- `Denis_PaitingWall_C:ExecuteUbergraph_Denis_PaitingWall`: the dialog anim (`RandomIntegerInRange(5, 6)`); host only, a replica runs no task. `UDenisTask:FindWallToPaint` (native) may pick the wall at random *(hypothesis)*; host only.
- `DenisDecal_C:ExecuteUbergraph_DenisDecal`: material pick, kept in `ArrayIndex` (saved as `DecalArrayIndex`). A copy the litter sync spawns gets the host's `ArrayIndex` before BeginPlay, so it doesn't roll.
- `GoToBusStop_C:ExecuteUbergraph_GoToBusStop`: tourist count; host AI only.
- `RuinSpawner:TrySpawnRuin` (native) may roll too *(hypothesis)*; the client logs when it spawns nothing.

## Open questions / next traces

- [ ] **Storm on a client:** does `SpawnEvent` with the client's controller and the host's `FGSSEventTime` show the storm, and does the client's copy end within a game minute of the host's? Log lines: `started the host's Event_SandstormSpawn_C` and `host's Event_SandstormSpawn_C ended`. If the storm never shows, trace the host's `Event_SandstormSpawn_C:InitializeEvent` with `[Params]` on it and `SandstormSpawner_BP_C:EnableSandstorm`.
- [ ] **What ends the storm:** the client's ending relies on zeroing `CurrentTime` and `MaxTime` *(hypothesis: the minute tick compares them with the clock with `LessEqual_IntInt`)*. A host trace of a whole storm with `GSSEvent:SetCurrenTime` and `GSSEvent:FinishEvent` settles it.
- [ ] **TrySpawnRuin:** does it always spawn on an empty spawner? Log line on the client: `TrySpawnRuin made none`.
- [x] **Graffiti look through the litter sync:** done (`maintenance.md`, "Implemented: graffiti look"). Still to check in game: the client copy shows the same tag at the same size as the host's (the host's `graffiti look: material N, ..., scale (...)` against the client's `graffiti N made here, scale (...)`), and painting the wall on either machine clears it on both. If the copy's material differs, `DenisDecal_C:ReceiveBeginPlay` rolls even with `ArrayIndex` set; trace it with `[Params]` on `KismetMathLibrary:RandomIntegerInRange`.
- [ ] **What `Fake` marks:** a fake decal is not reported as cleaned by a client, on the guess that it removes itself (`DestroySelf`, the timer in its ubergraph). A host trace of Dennis spraying with `DenisDecal_C:DestroySelf` and `DenisDecal_C:ReceiveBeginPlay` settles it.
- [x] **Dennis himself:** his controller is `AI_Denis_C`, not `AI_Human_C`, so the customer sync never saw him; `DennisShare` shows him now. Still to check in game: with Host tools, Send Dennis on the host; the client logs `host's Dennis N (Customer_Denis_C) arrived, showing him`, he walks (not slides) to the same wall, sprays with smoke as the graffiti appears, and `host's Dennis N left; replica removed` as he vanishes at home. If he slides in his idle pose, the warning `Dennis_Animbp_C has no Speed or AiMovementState` or a wrong `k_path_moving` is the place to look.
- [ ] **A save with Dennis out:** a host save while he walks (F5) should leave him out of the file *(hypothesis from `IsDennisClass_Helper`)*. Load it: if a Dennis stands at the house, the native save keeps him, and a joining client would remove its copy (`removed this game's own Dennis`).
- [ ] **RV Dennis:** `SetupForRV` tags a Dennis `RV`, and nothing in the dump calls it. Neither side touches an `RV` Dennis; whether one exists and how it reaches the station is unknown.
- [ ] **Stink bomb at a client:** with the host away, a client goes within 4 m of the host's Dennis while he stands still and isn't spraying (his throw needs him stopped and no montage playing; the player may move). The host logs `Dennis N threw a stink bomb at player P`; both machines see the throw and the cloud at his feet; only the client is slowed (walk speed 100 for about 3.7 s). Static only: the replica's `bombThrow` notify spawning the bomb on the client is untested, as is the cloud reaching a client 4 m off (it grows to 230 cm, the same as for the host's player). If the client sees the throw but no cloud, trace the client with `Dennis_Animbp_C:AnimNotify_bombThrow` and `StinkBomb_bp_C:ReceiveBeginPlay`.
- [ ] **Broom and employees on graffiti:** `maintenance.md` leaves open whether anything but painting removes it.
- [ ] **Bus:** check that the bus, its driver and the tourists appear on a client (`host customer N (AmericanBUS...)` in the client log) and that no second bus comes.
- [x] **Wall paint:** the colour and durability now follow the host (`maintenance.md`, "Implemented: wall paint"). `GlobalEventSubsystem.OnDenisDecalPaintedOver` still fires only on the painter's machine.
- [ ] `Event_Elvis_C` (Halloween) still runs on every machine; it spawns at a set time, so a client may show its own Elvis next to the host's replica *(hypothesis)*.

## Sources

- Headers: `research/dumps/build-22000268-full/CXXHeaderDump/GSS2.hpp` (`UGSSEvent`, `FGSSEventTime`, `UGSSFunctionLibrary`, `ARuinSpawner`, `ADirtyDecal`, `AInteractableDecal`, `ACustomizationHousePart`, `UGlobalEventSubsystem`, `FSavedInteractableDecals`, `FSavedDefaultActor`), `Engine.hpp` (`UDecalComponent`), and the `Event_*`, `DenisDecal`, `P_Sandstorm_BP`, `SandstormSpawner_BP`, `RuinSpawner_BP` headers.
- Pak assets the dump never loaded (`kdis.py`): `Event_Denis` (ubergraph), `Customer_Denis` (ubergraph, `TryThrowBomb`, `SetupForRV`, `IsDennisClass_Helper`), `AI_Denis`, `BT_Denis` (imports), `Denis_PaitingWall` (ubergraph, `Decalspawn`), `Dennis_Animbp` (ubergraph, `PlaySound`), `DenisDetroyer`, `StinkBomb_bp`, `Prolog_DenninsSpraying_01_Montage` (one section, no loop; notifies `SpawnSpray`, `DespawnSpray`, two `PlaySound`).
- `tools/AssetExport` (CUE4Parse) with `bp2txt.py`: `Customer_Denis` (`TryThrowBomb`, `ThrowBomb`, `AlllowBombThrow`), `Dennis_Animbp` (`AnimNotify_BombSpawn`, `AnimNotify_bombThrow`), `StinkBomb_bp` (overlaps, `ResetPlayerSpeed`, the `SphereSize` curve), `StinkBomb_Fake`.
- Bytecode: `Event_Bus_C`, `Event_Denis_C`, `Event_Sandstorm_C`, `Event_SandstormSpawn_C`, `Event_BP_C`, `SandstormSpawner_BP_C`, `P_Sandstorm_BP_C`, `RuinSpawner_BP_C`, `DenisDecal_C`, `BikerDecals_C`, `CustomizationHousePart_BP_C`, `CameraSnapPoint_C`, `GoToBusStop_C`, `Employee_Cleaning_C`.
- Object dump: the two `SandstormSpawner_BP_C` in `GSS_Sandstorm`, 14 `RuinSpawner_BP_C` in `Logic_Main`, events outered to `GSSPlayerController_BP_C`.
- Trace: `research/traces/2026-12-02_continue-from-menu.log` (event spawns at load, Denis minute ticks).
