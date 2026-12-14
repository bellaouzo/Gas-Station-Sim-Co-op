# Research tools

Tools for finding out how the game works before writing sync code for it. What we have learned so far is in [findings.md](findings.md) and [systems/](systems/README.md).

Dumps and extracted files are game IP. They go in git-ignored folders and are never committed.

## UE4SS dumps

`.\scripts\dump-game.ps1` starts the game. You load a save, and CoopProbe runs every dumper (objects, CXX headers, USMAP, Lua types, actors). The script then copies the results into `research\dumps\build-<steam build>\`.

- Dumpers only see loaded classes, so always dump with a save loaded.
- In game, **F11** re-runs the dump. Collect afterwards with `-CollectOnly`.

### Looking things up

`.\scripts\find-class.ps1` reads the dumps of the newest build (the `-full` dump first) without opening them by hand:

```powershell
.\scripts\find-class.ps1 WashableCarMesh          # the class block: fields with offsets and sizes, functions, parents
.\scripts\find-class.ps1 00_Mask -Parents         # the same, plus every parent's block
.\scripts\find-class.ps1 -Fn AddMoney             # every function whose path contains AddMoney, with its parameters
.\scripts\find-class.ps1 TaskBase -Fn Finish      # only TaskBase's functions
```

- **Names:** the name may be the dump's own (`AWashableCarMesh`), the name without its `U`/`A`/`F`/`I` prefix or `_C`, or an object path (`/Game/X/Y.Y_C:Func`). Enums work too (`ETaskResult`).
- **Misses:** a name that isn't there lists up to 20 names containing it, and exits 1.
- **Other builds:** `-Dump` takes a dump folder or a build ID.
- **Shared code:** `scripts/lib/Dumps.ps1` picks the dumps, the same way for `check-hooks.ps1` and `diff-dumps.ps1`.

## FModel

FModel (`tools\FModel\FModel.exe`, git-ignored; download it from [fmodel.app](https://fmodel.app)) browses the game's pak.

1. In *Settings > Directory selector*, add the game folder `...\Gas Station Simulator`.
2. Set the UE version to **GAME_UE4_27** and leave the AES key empty.
3. Optionally set *Settings > Mapping file* to the dumped `Mappings.usmap`.

## GSSTracer

GSSTracer answers "which game functions run when I do X?". Build and deploy it with:

```powershell
.\scripts\build.ps1 -Target GSSTracer
.\scripts\deploy.ps1 -Mod GSSTracer
```

Then in game:

1. Load a save and stand still. Press **F3** to record a 5 s baseline, which mutes the idle noise.
2. Press **F2**, do the action (sell an item, pump fuel, ...), then press **F2** again.
3. Read `ue4ss\Mods\GSSTracer\traces\trace-<role>-<time>.log`. It has an indented call tree and a summary of every function that fired.
4. **F4** clears the mutes.

The role comes from `GSSCOOP_ROLE` (`launch-two.ps1` sets `host` and `client`). Without one, the file is named after the process ID, so two instances never write the same file. The header names the GSSTracer version, the game build (from Steam's appmanifest), the role, the process ID, the wall-clock start and every filter setting the trace ran with.

### Settings

Filters live in `Mods\GSSTracer\config\GSSTracer.ini`. The file is read again at every F2 and F3, so an edit applies to the next trace without restarting the game. A change to `[Hooks]` or the include and exclude filters installs the hooks again; the baseline mutes are kept.

- To see argument values, add the function to `[Params] Functions`.
- Functions in `[Baseline] Keep` survive F3.
- To see what a Blueprint function reads (casts and field reads aren't calls, so no trace shows them), put its full path in `[Debug] DumpScript`, for example `/Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C:StartTask`. Several paths are `;`-separated. At the next F2, GSSTracer writes `traces\script-<Class>-<Function>.txt`: the bytecode in hex, then each function call (`call`, `vcall`) and property (`prop`) it refers to, with its offset. A path no loaded function has is logged as an error in `UE4SS.log`.
- An older INI has no `[Debug]` section. Add `[Debug]` and `DumpScript=` by hand, or delete the INI to get every section with its comments.

### Comparing traces

```powershell
.\scripts\trace-diff.ps1 a.log b.log              # functions only in one trace, and ones that ran a different number of times
.\scripts\trace-diff.ps1 a.log b.log -Loose       # K2Node_..._8 and _14, or OnCompleted_<guid>, count as one function
.\scripts\trace-diff.ps1 a.log b.log -Calls -Match ':AddMoney'   # the call lines, with their arguments
```

- **Default:** compares the summary blocks as sets with counts.
- **`-Calls`:** compares the call lines instead, without times, indents and instance numbers, so the host's and the client's traces of one action can be lined up.
- **Filters:** `-Match` keeps paths matching a regex, and `-Counts` lists only the count changes.
- **Cut traces:** a trace without a summary (the game closed while recording) is counted from its call lines.
- **Exit code:** 0 when they match, 1 when they differ.

## CoopProbe

CoopProbe is the UE4SS Lua research mod used for the feasibility spike and the dumps. Each instance logs to `Mods\CoopProbe\probe-<role>.log`.

| Key | What it does |
|---|---|
| Ctrl+F2 | Log the pawn and net state. |
| Ctrl+F3 | Spawn a test cube. |
| Ctrl+F4 | Live read: snapshot. |
| Ctrl+F6 | Live read: watch changes. |
| Ctrl+F8 | Live read: time test. |
| Shift+F2 | Log every customer's active task and its patience timers every 2 s. |
| Shift+F4 | Log each customer's in-car state (hidden, attachment, anim flags, montage) whenever it changes. |
| Shift+F6 | Dump every bool and number of each seated customer's body animation instance, to diff host and client. |
| Ctrl+F11 | Arm listen-hosting on the next save load. |
| Shift+F11 | Join. |
| F11 | Run every UE4SS dumper. |

**UI spike.** Off by default. Turn it on with `UI_SPIKE = true` in `main.lua`, or start the game with `COOPPROBE_UISPIKE=1`. It logs the pause calls and pause state, dumps the main menu widgets and save slots, and draws test text on the HUD. Shift+F3 adds two test buttons to the main menu, and Shift+F8 dumps the menu again.
