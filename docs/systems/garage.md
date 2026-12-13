# Garage: repairs and tires

> **Status:** syncing, tested with two players on 2026-12-10 (broken parts, fixes, the lift button, its movement and countdown, one player per part). Another player's minigame is shown (tested 2026-12-10). The lift's screens, the end of a job on clients and the repair stats for clients are in (2026-12-12, untested). Mapped from static sources only: no trace covers a repair yet (see the open questions).
> **Sources:** dumps `research/dumps/build-22000268-full` (headers, UHT specifiers, bytecode), `CarLift_BP`, `Garage_HUD`, `WBP_GenericGarageScore`, `Garage_BP` and `GoToCarRepair` exported with `tools/AssetExport` (full bytecode, widget trees, defaults), native bodies read from the shipping exe (build 22000268), `research/traces/2026-12-02_workshop-restore-upgrade.log` (a repair customer spawning, 35.4 s).
> **Needed by:** "Garage, repairs and tires".

## Summary

A repair customer drives onto a car lift in the workshop. A player raises the lift, then fixes each broken part by clicking it with the matching replacement in hand, which starts a short minigame. When the last part is done the customer pays and drives off. In co-op the job, the pay and the dice that pick the broken parts belong to the host; any player should be able to raise the lift and fix parts.

## Classes

| Class | Kind | Role |
|---|---|---|
| `ACarLift` / `CarLift_BP_C` | native / BP | The lift. `CurrentVehicle` (0x578), `bIsLiftedUp`, `bIsBlockedLiftedDown`, `TimesPerLevel`. `PutInCar` / `PutOutCar` are BlueprintNativeEvent, `StartCarLift`, `Reset`, `PlayerTargets` BlueprintImplementableEvent, `FinishCarLiftGame` a plain native. The BP has the two buttons (`Button`, `Button1`), the `MoveLift` timeline and two screens: `Screen1Text1` / `Screen1Text2` are fixed "Parts to Repair" labels, `Screen1Text` / `Screen2Text` the number, written only by `UpdateScreenTexts(BrokenParts)` |
| `AGarage` / `Garage_BP_C` | native / BP | The workshop building: `CarLiftRefs`, `GameWidgetREF`, `bFirstCustomerServed`, the garage game and minigame events |
| `AVehiclePart` | native | A part of a car (`AProduct`): `bNeedsFixing` (0x388), `bIsBroken` (0x389), `bReplacementFailed` (0x390), `RequirmentVehiclePartToFix`. `UpdateVehiclePart`, `StartVehicleMinigame`, `InteractMode` are BlueprintNativeEvent; `TryBroke` is a plain native |
| `AGSSWheeledVehicle` | native | `VehiclesParts` (0x4B0), `bVehicleWasFixed` (0x2E8), `VehicleHoodState` (0x51C), `VehicleInteractMode`, `CheckCarIsFixed`, `GetVehiclePartsStatus`, `OnVehiclePartUpdated` |
| `GoToCarRepair_C` (`UCustomerRepairCar`) | BP task | The customer's job: drives in, `LoadLift`, `PutInCar`, reads `bVehicleWasFixed` (VIP progress or penalty) |
| `AMinigameBaseCamera` children | native / BP | One per repair kind (below). Their C++ finish ends every minigame |
| `Garage_HUD_C` (`AGarage.GameWidgetREF`) | widget | The garage HUD: the start animation (`StartCountingAnimation`, `Repair_WBP_C`), the hints, and the "repaired N of M" counter (`WBP_GenericGarageScore_C:UpdateValues(fixed, broken)`). It also has a `Timer_Overlay` with `Minut` / `Sec` texts, but that overlay is collapsed in the asset and nothing writes them: **there is no repair timer in this build** ("The lift's screens and the HUD" below). `Garage_Minigame_C` and `Garage_Overlay_C` are older widgets nothing creates |

| Repair (`EGarageMinigame`) | Part in `VehiclesParts` | Minigame actor |
|---|---|---|
| `WHEEL_REPLACE` | `Wheel_BP_C` (`AWheel`), Wheel1 to 4 | `MinigameCamera_WheelReplacement_BP_C` |
| `MIRROR` | `00_Mirror_Base_C` children, MirrorL / R | `MinigameCamera_Mirror_Proper_BP_C` |
| `SCRATCH_REMOVER` | `CarDoor_Base_BP_C` (`ACarDoor`), CarDoorLeft / Right; its own BP `SimpleInteraction` starts it | `CameraMinigame_ScratchRemover_BP_C` |
| `OIL_CHECK` | `Oil_Check_C` | `CameraMinigame_OilCheck_C` |
| `COOLANT_CHECK` | `Coolant_BP_C` | `MinigameCamera_CoolantRefill_C` |
| `BATTERY_CHECK` | `Acumulator_BP_C` (needs the hood open) | `CameraMinigame_BatteryReplacement_C` |
| `SPARKPLUG_CHECK` | `SparkPlugs_BP_C` | `CameraMinigame_SparkplugReplacement_BP_C` |

The replacements in hand are plain `VehiclePart` BPs (`Wheel_Fix_BP_C`, `MirroFix_C`, `Oil_Check_Fix_BP_C`, `Coolant_Fix_BP_C`, `Acumulator_Fix_BP_C`, `Sparkplug_Fix_BP_C`, ...), sold on the workshop's shelves (`BigStandTire_C`, `StandMirror_C`, `StandScratchFix_C`), which `ShelfShare` already shares.

## State

| Where | Type | Meaning | Changes when |
|---|---|---|---|
| `AVehiclePart.bIsBroken`, `bNeedsFixing` per `VehiclesParts` entry | bools | Broken now; part of this job (stays true once repaired) | `TryBroke` at spawn, `UpdateVehiclePart` at a fix |
| `AVehiclePart.bReplacementFailed` | bool | The last fix was a failed minigame: not broken, but the job fails | `UpdateVehiclePart(false, false)` |
| `AGSSWheeledVehicle.bVehicleWasFixed` | bool | The car counts as repaired | `CarLift_BP_C` *(hypothesis: when no part is broken)* |
| `ACarLift.CurrentVehicle`, `bIsLiftedUp` | object, bool | The car on the lift; lift up | `PutInCar`; the lift button |
| `AGSSWheeledVehicle` interact mode (0x550) | bool | Parts that need fixing can be clicked | `VehicleInteractMode`, from the lift |

Minigame progress (oil and coolant amounts, plug choice, scratch decals) lives only on the minigame actor and dies with it.

## Flow

From bytecode lists and native bodies; the order inside `CarLift_BP_C` is a hypothesis until traced.

1. Spawn: `00_Vehicle_C` ubergraph, `IsRepairQuest`, then `VehiclePart:TryBroke(Chance, RequiredGarageLevel)` on some parts (N). `TryBroke` returns early below that garage level, else rolls `FRand` and, on a hit, sets `bNeedsFixing` and `bIsBroken`; it always ends with `UpdateVehiclePart(bIsBroken, true)` (traced at spawn, 35.461).
2. `GoToCarRepair_C` drives in and calls `CarLift_BP_C:LoadLift` and `PutInCar(car)`: `CurrentVehicle`, the car attached, `OnVehiclePartUpdated` bound to `CarLift_BP_C:UpdateVehiclePart`, the customer's `OnBeginFinishTaskCharacter` bound (hypothesis).
3. A player clicks a lift button: `CarLift_BP_C:SimpleInteraction(Pawn, UPrimitiveComponent)`, `CanBeInteractable` (needs `CurrentVehicle`), then `StartCarLift`: the `MoveLift` timeline, `bIsLiftedUp`, `StartGarageGame` (checks `IsGameplayStuffUnlocked`, broadcasts `OnGarageGameStartedEvent`, starts the HUD timer, `TimesPerLevel[level - 1]`), `VehicleInteractMode(true)`.
4. `VehicleInteractMode(true)` on a repair car turns collision off on every part with `bNeedsFixing` false (except the hood), so only the job's parts can be clicked. Nothing on the part checks the lift itself.
5. The part click (C++ `SimpleInteraction` override, no UFunction): the battery refuses with the hood closed; a held replacement whose class is `RequirmentVehiclePartToFix` is destroyed and `StartVehicleMinigame(Pawn, true, "Success")` runs (ProcessEvent, the part BP spawns the minigame camera); anything else gets `"WrongItem"`.
6. Minigame end (C++ `AMinigameBaseCamera` finish): spawns its trash (broken wheel, used remover, empty bottle, old battery or plug) whether it succeeded or not, restores the player, calls `PartToFix->UpdateVehiclePart(false, bSuccess)` (ProcessEvent), broadcasts `OnGarageMinigameEnded`, destroys itself.
7. `UpdateVehiclePart` (native body) sets `bIsBroken` and `bReplacementFailed = !WasFixedSuccessfully` and broadcasts `OnVehiclePartUpdated(this, Broken)`; it pays nothing.
8. `CarLift:FinishCarLiftGame` (native), called only from `CarLift_BP_C`'s ubergraph (bytecode 2962). Two ways reach it, both through `StartCarLift` while the lift is up and not `bIsBlockedLiftedDown`: the lift's `UpdateVehiclePart` (bound to the car's `OnVehiclePartUpdated` by `StartCarLift` and `LoadLift`) finds no broken part left and calls `StartCarLift(Instaginator)` (only if the stored `Instaginator` is a `GSSPlayerCharacter`), or a player presses a lift button while it is up. Just before the call the BP plays the lift sound, broadcasts `Garage.OnGarageGameFinishedEvent(lift, car)`, sets `bIsLiftedUp` false and the car's `bVehicleWasFixed` **true on every finish**; after it, `MoveLift` runs back down. So the last fix finishes the job inside that fix's `UpdateVehiclePart` call, and lowering the lift early ends it as a failure. The native body: customer from the lift's waypoint, closes the hood; with a garage worker assigned it fixes from stock itself, else it needs the local player, sums the parts' prices, and fails the job if a part is still broken or a replacement failed. It broadcasts the customer's `OnCharacterMiniGameFinished` (0x5B8; to `Task Result`: `AddGarageMoney`, `AddMoney`, popularity, `CARS_REPAIRED` +1 on success) and calls the task's `FinishBeginTask`. The worker branch alone also adds `CARS_REPAIRED` +1 natively to the local player's StatKeeper (`stats.md`). Both branches build an event named `car_repaired` with `amount` and `by_employee` *(hypothesis: analytics, not a stat)*.
9. In game (Host tools "Fix the cars on the lifts", 2026-12-10): calling `UpdateVehiclePart(false, true)` on each broken part of a lifted car on the host finishes the job and the customer pays and leaves.

## The lift's screens and the HUD

From the exported `CarLift_BP`, `Garage_HUD` and `WBP_GenericGarageScore` (bytecode with jumps, widget trees, class defaults) and the exe.

- **Lift screens:** `UpdateScreenTexts(BrokenParts)` writes the count, two digits, to `Screen1Text` and `Screen2Text`. The lift calls it with the car's broken parts when `MoveLift` finishes going up, after every `OnVehiclePartUpdated` of its car while its job runs, and from `LoadLift`; with 0 when `MoveLift` finishes going down. The labels above the number are fixed text.
- **No repair timer.** `Garage_HUD_C`'s `Minut` and `Sec` ("00") sit in `Timer_Overlay`, which is `Collapsed` in the asset, is not a variable and has no binding; no bytecode writes either text. `ACarLift.TimesPerLevel` (class default 90, 100, 120 s) is read only by `GetMiniGameTimeRemaining` (body 0x1413294a0: `TimesPerLevel[level - 1]`, else 1.0), a constant, not a countdown; its exec thunk is its only caller in the exe and no Blueprint calls it. Nothing finishes a job on time, so a job lasts until the last fix or a lift press.
- **HUD counter:** `Garage_HUD_C:OnGameStarted(lift, car)` (from the lift's `ShowGarageStartWidget` when `MoveLift` finishes up, or `OnCarLiftVolumeChange` when the player walks to a lift with a car) makes a `WBP_GenericGarageScore_C` and binds `CustomEvent_0` to the car's `OnVehiclePartUpdated`, which calls `UpdateValues(fixed, broken)` from `GetVehiclePartsStatus`. `OnGarageGameFinishs(lift, car)`, bound to `Garage.OnGarageGameFinishedEvent`, unbinds it, clears `GarageGameIsStillOn` and hides the HUD (`Show(false)`).
- **On a client before this change:** its lift runs `MoveLift` from `GarageShare`, so the screens and the HUD counter were set when the lift finished moving, and the counter follows the replica's parts (each `UpdateVehiclePart` the client makes broadcasts the replica's `OnVehiclePartUpdated`). But the lift's own `UpdateVehiclePart` is never bound there (no `StartCarLift`), so the screens kept the count from when the lift went up, and `OnGarageGameFinishedEvent` is only broadcast on the host, so the HUD counter stayed up after the job.

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `CarLift_BP_C:SimpleInteraction` | block (client) | The lift button: sent to the host as action 103 |
| `VehiclePart:UpdateVehiclePart` (via the part BPs) | none, polled | Fixes show as `bIsBroken` falling; polled 4 times a second |
| `00_Vehicle_C:VehicleInteractMode` | post (host) | Already recorded by `VehicleStateShare` as "parked", so replicas get interact mode |
| `CarLift_BP_C:CanBeInteractable` | post (client) | True for the buttons of a lift holding a host car |
| `CarLift:FinishCarLiftGame` | pre / post (host) | **Used:** `RepairStats` opens a shared `StatCreditScope` for the players who fixed the car's parts. The hook sees bytecode calls (UE4SS swaps the native's `Func`) |
| `CarLift_BP_C:UpdateScreenTexts`, `Garage_HUD_C:OnGarageGameFinishs` | call (client) | **Used** by `LiftScreens` |
| `CarLift:FinishCarLiftGame` (block), `VehiclePart:TryBroke` | none | Natives called from bytecode, can't be blocked (ADR 0002). A client's lift now holds the host's car (`CurrentVehicle` only), but its job is never started there (no `StartCarLift`, no `PutInCar` binding), so it shouldn't reach the first *(hypothesis)*; the host's parts overwrite the second |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Which parts are broken (RNG) | host | Set their replica's `bNeedsFixing` and `bIsBroken` to the host's |
| A part fixed | the player who fixes it | The client's own minigame runs on its replica; the fix goes to the host (action 102), which makes the same `UpdateVehiclePart` call |
| The lift going up or down | host | A client's button press is made on the host's lift (action 103); the client's lift moves with the host's |
| Finishing and paying | host | Nothing: the replica has no customer and the client's lift no car |
| Trash from a minigame, the replacement used up | the fixing player | Local; litter and item sync carry them |

## Implemented: repair cars (protocol 34, `game/maintenance/GarageShare`, `GarageParts`, `core/sync/GarageSync`)

`GarageCar` (227, host to all), `GarageCarGone` (228), action 102 (GarageFix) and action 103 (GarageLift); `docs/protocol.md` has the wire format. Runs with `[Sharing] ShareCustomers`, since the cars are the host's customers.

- **Host:** 4 times a second, every host customer car that is a repair car (`VehicleOptymalizeType` 2) or sits on a lift is read: each part's `bIsBroken` and `bNeedsFixing`, the lift it is on (its `EntityBind` id) and whether that lift is up, and `bVehicleWasFixed`. A change goes out as `GarageCar`; a car no longer tracked as `GarageCarGone`. Joiners get all of them.
- **Client, parts:** for each car it writes `bNeedsFixing` and calls `UpdateVehiclePart` on the replica's parts that differ, so the outlines and the clickable parts match the host's, and calls `VehicleInteractMode(true)` again if the replica already is in interact mode. A part that goes from broken to fixed on its own is this player's fix: it is sent as action 102 with whether the minigame succeeded (`bReplacementFailed`), and left alone until the host answers. Denied puts it back to broken.
- **Host, action 102:** fixes the same part with `UpdateVehiclePart(false, success)`; the game then finishes and pays as for its own player.
- **Client, lift button:** `CarLift_BP_C:SimpleInteraction` on one of the lift's two buttons is skipped and sent as action 103 (lift id, button). The host presses the same button of its lift with its own pawn, so the game's own checks decide. While the host has a car on that lift, `CarLift_BP_C:CanBeInteractable` answers true for its buttons here, since the client lift's own checks fail (first test: the button never lit up).
- **Client, car on the lift:** while a host car is on a lift, the client lift's `CurrentVehicle` is set to its replica (the field only, not `PutInCar`), and cleared when it leaves or the session ends. `Garage_BP_C` outlines broken parts from the lifts' cars, so the highlight key needs it *(hypothesis)*.
- **Client, countdown:** when a host lift seen down with a car goes up, the client calls the garage HUD's `StartCountingAnimation` with its own pawn and plays the lift's `CarLiftSound`, the parts of `StartGarageGame` that show (3, 2, 1). `StartGarageGame` itself isn't called, so the client's HUD timer and the job's start event stay the host's. A lift already up when the player joins shows no countdown.
- **Who is repairing what:** each machine reads `PartToFix` of its live `MinigameBaseCamera` actors 4 times a second. A client sends a change as action 104 (part, or 255 when it left); the host keeps one part per client and marks those and its own player's part with bit 4 in `GarageCar`. On each machine a part someone else is repairing gets `SetActorEnableCollision(false)` every poll (interact mode turns it back on) and collision back when they leave, so it can't be clicked.
- **Client, lift:** when a host lift with a car goes up or down, the client's lift runs its `MoveLift` timeline that way and sets `bIsLiftedUp` (hypothesis: the timeline's update moves the platform and nothing else needs the car). Lifts raised this way go back down when the session ends.
- **Logs** (`[GSSCoop/garage]`): host `repair car N: 2 of 14 parts broken, on lift 31 (up)`, `player P fixed part I (Wheel1) of car N; done here too`, `player P pressed button B of CarLift_BP_2 (car on it, was down); pressed here`; client `host car N: its replica here has 0 of 14 parts broken; the host's 3 of 14 parts broken, on lift L (down); 3 to set` (once per car), `host car N: set K part(s) to the host's (...)`, `host car N is on lift L here`, `lift L: the job's countdown shown here`, `repairing part I of host car N; telling the host`, `another player is repairing Wheel1_...; it can't be clicked here`; host `player P is repairing part I of car N; locked here`, `fixed part I (...) of host car N here; asking the host`, `pressed button B of lift L; asking the host`, `host lift L went up; moved the lift here`.

### Implemented: watching

Protocol 37 (`RepairShape`, `RepairPoses`), `ShareCustomers` and `ShowOtherPlayers`; `game/maintenance/RepairWatch`, `RepairReads`, `core/sync/RepairFeed`.

- **Player in a minigame:** 10 times a second it finds the `MinigameBaseCamera` whose `PartToFix` is the part GarageShare saw it repairing, and reads the actor's mesh components (`K2_GetComponentsByClass`, slot = index, at most 24). Hidden ones and those named `*Ghost*` (the outline of where a piece goes) are left out. Each is read as a `ToolPart` against the car's pose. `PartsToHide` gives the car meshes the minigame hides, named by owner (the car, or a part's index) and component name. `GarageMingameType` gives the kind. In the door minigame (`SCRATCH_REMOVER`) every live `AScratchActor` is read too: its decal material (the parent of `MDI`, one of `ValidScratchMaterialInstances`), pose and scale against the car, `DecalSize`, and `CurrentHealth / BaseHealth`. `AScratchActor::DamageScratch` (0x14156fdf0) clamps `CurrentHealth` and sets `MDI`'s scalar `Opacity` to that ratio, so the ratio is the scratch's look. Each scratch keeps one slot while it lives.
- **Sending:** `RepairShape` when it starts, when a mesh shows, goes or changes, and every 5 s; `RepairPoses` with the meshes that moved more than 0.2 cm or 0.5 degrees, and each once a second. A new part ends the old one first; the end is `RepairShape` with `active` false, sent as soon as the part's `bIsBroken` goes false. The minigame's actor stays alive about 30 s after the fix with its meshes hidden (seen in the first test), so waiting for it left the watchers' car without its wheel that long. Through the host, which shows it and relays it, like checkouts.
- **Watchers:** plain copies of the meshes (`StaticMeshActor` or `SkeletalMeshActor` with the anim, no collision) placed against their own copy of the car, so they follow a lift. Poses are interpolated 0.15 s behind. The listed car meshes get `SetHiddenInGame(true)` (only those that weren't hidden) and back when the minigame ends, the player leaves or 8 s pass with nothing heard. The name tag reads "Repairing a wheel" (mirror, scratches, the oil, battery, coolant, spark plugs) and the puppet faces the first mesh. Scratches are plain `DecalActor` copies with the same material, `DecalSize` and pose, and their `Opacity` set on a dynamic instance; a scratch is sent again when its opacity moves by 0.1.
- **Logs** (`[GSSCoop/garage]`): `sharing this repair of a wheel on car N (part I, M meshes, K car meshes hidden) with the other players`, `the repair of part I of car N ended`; watchers `player P is repairing a wheel on car N (...)`, `player P finished repairing part I of car N`.
- **Not verified:** which meshes each minigame has and whether they sit within 1000 cm of the car (a skipped mesh logs `mesh(es) of this repair are too far from the car`); whether `DecalSize` set before `SetDecalMaterial` takes on a spawned `DecalActor`; the minigame's hands, if it has any, show as meshes too.

### Implemented: the lift's screens and the end of a job on clients (`game/maintenance/LiftScreens`)

No wire change: it reads the `GarageCar` the client already has.

- 4 times a second, for each host lift with a car: while the host's lift is up, the client's lift gets `UpdateScreenTexts` with the number of the host car's broken parts whenever it differs from what it last wrote; when the lift comes down, 0. So each fix shows on the screens, as on the host. A lift nothing was written to is left alone.
- When a host lift that was up comes down, the host's job is over (both ways to end a job lower the lift). The client calls its garage HUD's `OnGarageGameFinishs(lift, replica)`, as the host's `OnGarageGameFinishedEvent` does there, so the repair counter closes. The HUD is the lift's `GameWidgetREF`, else the garage's.
- **Logs** (`[GSSCoop/garage]`): `host lift L came down: the job is over, its HUD view closed here` (info), `lift L: its screens show N part(s) to repair` (verbose), `lift L: UpdateScreenTexts failed; its screens stay as they are` (warning, once).
- **Not verified:** whether the HUD's `Vehicle` is the replica when the job ends (the HUD only acts when it is); whether a client who joins with a lift up sees the counter (only once it walks to the lift).

### Implemented: repair stats for the players who fixed the parts (`game/maintenance/RepairStats`, `core/sync/GarageCredits`)

See `stats.md` ("Implemented: garage jobs"). The host records the client behind each action 102 before making the fix, and opens a shared stat credit around `FinishCarLiftGame`.

### Fixed here: outlines while holding Shift

`Garage_BP_C` outlines the broken parts while the player holds `Minigame_SpecialAction_01` (Shift): `IsHighlightingVehicleParts_0` and `SetRenderCustomDepth(true)` on each mesh in `LitUpMeshes`, and `RemovePartsOutline` on release. Looking at one of those parts and away turns its custom depth off in the game's own hover code, so it stays dark until Shift is pressed again. Nothing else in the mod touches outlines, so this is the game's own behaviour. `GarageShare::update` puts `bRenderCustomDepth` back on `LitUpMeshes` each frame while the flag is set (`keep_parts_outlined`).

Not synced yet: the replica car's position on a raised lift (it follows the host's car transform, if that is sent while parked), and one player per lift. There is no job timer to sync ("The lift's screens and the HUD").

## Randomness

`VehiclePart:TryBroke` (`rng.md` #5): a replica still rolls its own, and `GarageCar` overwrites it. The minigames' own rolls (scratch count, oil and coolant safe zone, plug choice) stay local, since only the result is shared.

## Open questions / next traces

- [ ] **Trace a solo repair** (wheel and mirror, one failed on purpose if possible). Settled statically since ("Flow" 8, "The lift's screens and the HUD"): what calls `FinishCarLiftGame` (the last fix or a press while up), who sets `bVehicleWasFixed` (the lift BP, on every finish) and the timeout (there is none). Still open: what a failed minigame pays and how the car leaves the lift. Add to `[Params] Functions`: `:UpdateVehiclePart;:StartVehicleMinigame;:TryBroke;:PutInCar;:PutOutCar;:LoadLift;:StartCarLift;:StartGarageGame;:FinishCarLiftGame;CarLift_BP_C:SimpleInteraction;CarLift_BP_C:Reset;CarLift_BP_C:OnBeginFinishTaskCharacter;:VehicleInteractMode;:OnHoodInteraction;:CheckCarIsFixed;:GetVehiclePartsStatus;:FinishMinigame;:OnGarageGameStarted;:OnGarageGameFinished;:OnGarageMinigameEnd;:OnFinishedTask;:AddGarageMoney;CarDoor_Base_BP_C:SimpleInteraction;:SetHandleActor;:ClearHandleActor`, plus `:UpdateScreenTexts;StatKeeper:AddValue`. Settles those two (`PutOutCar` is never called) and confirms the stat credit order: `FinishCarLiftGame`, then `Task Result`, then `StatKeeper:AddValue(CARS_REPAIRED)` inside it.
- [ ] Can parts be fixed with the lift down? (Interact mode may come from parking, not the lift.)
- [x] Does `MoveLift` alone move a client's lift? Yes (first test, 2026-12-10).
- [x] Does the client lift's `MoveLift` finish, now with a car set, start anything on the client? From the bytecode: going up it calls the HUD's `OnGameStarted` (the counter) and `UpdateScreenTexts`; `VehicleInteractMode(true)` only for a `GSSPlayerCharacter` `Instaginator`, which a client lift never has; no `StartGarageGame`. Going down it calls `VehicleInteractMode(false)` on the replica, `UpdateScreenTexts(0)` and clears `CurrentVehicle` (which `seat_cars` sets again).
- [ ] First test: the client logged no part changes for a car with 3 broken parts on the host. The once-per-car line above shows whether the replica already matched or never read its parts.
- [ ] Does the host's car transform reach the replica while it sits raised on the lift?
- [ ] The customer flag at 0x6A8 that picks the worker or player path in `FinishCarLiftGame`.

## Sources

- Headers: `CXXHeaderDump/GSS2.hpp` (`ACarLift`, `AGarage`, `AVehiclePart`, `AWheel`, `AGSSWheeledVehicle`), `CarLift_BP.hpp`, `UHTHeaderDump/GSS2/Public/*.h` (specifiers), `GSS2_enums.hpp` (`EGarageMinigame`).
- Bytecode: `CarLift_BP_C`, `GoToCarRepair_C`, `Garage_Minigame_C`, `Wheel_BP_C`, `MirroFix_C`, `00_Mirror_Base_C`, `CarDoor_Base_BP_C`, `Oil_Check_C`, `Coolant_BP_C`, `Acumulator_BP_C`, `00_Vehicle_C`.
- Exported (`tools/AssetExport`, scratch only): `/Game/Blueprints/Buildings/Toilets/CarLift_BP` (ubergraph offsets above), `/Game/UI/UI_Garage_New/Garage_HUD` (widget tree: `Timer_Overlay` collapsed), `/Game/UI/UI_Garage_New/WBP_GenericGarageScore`, `/Game/Blueprints/Buildings/Houses/Garage_BP`, `/Game/Blueprints/AI/Humans/Task/GoToCarRepair`.
- Exe (build 22000268): `ACarLift::FinishCarLiftGame` 0x141321ca0 (thunk 0x1415adbd0; the worker branch's `AddValue` at 0x14132226e, the broadcast at 0x141322a02), `ACarLift::GetMiniGameTimeRemaining` 0x1413294a0 (thunk 0x1415add80, its only caller), the local StatKeeper getter 0x1413b1a30, `AVehiclePart::UpdateVehiclePart`, `AVehiclePart::TryBroke`, the part click, `AMinigameBaseCamera` finish, `AGSSWheeledVehicle::VehicleInteractMode`.
