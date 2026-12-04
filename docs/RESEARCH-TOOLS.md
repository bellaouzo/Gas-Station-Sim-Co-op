# Research tools

Tools for finding out how the game works before writing sync code for it. What we have learned so far is in [findings.md](findings.md) and [systems/](systems/README.md).

Dumps and extracted files are game IP. They go in git-ignored folders and are never committed.

## UE4SS dumps

`.\scripts\dump-game.ps1` starts the game. You load a save, and CoopProbe runs every dumper (objects, CXX headers, USMAP, Lua types, actors). The script then copies the results into `research\dumps\build-<steam build>\`.

- Dumpers only see loaded classes, so always dump with a save loaded.
- In game, **F11** re-runs the dump. Collect afterwards with `-CollectOnly`.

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
3. Read `ue4ss\Mods\GSSTracer\traces\trace-<time>.log`. It has an indented call tree and a summary of every function that fired.
4. **F4** clears the mutes.

Filters live in `Mods\GSSTracer\config\GSSTracer.ini`. To see argument values, add the function to `[Params] Functions`. Functions in `[Baseline] Keep` survive F3. Delete an old INI to get the new sections with comments.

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
