# Crash triage

How to read a crash report from a player: where the files are, whether GSSCoop caused it, and how to turn an address in `GSSCoop.dll` into a source line.

## What to ask for

1. The zip from `ue4ss\Mods\GSSCoop\collect-logs.ps1` (right-click, *Run with PowerShell*), made right after the crash and before the game is started again. Started again, the game opens a new GSSCoop log, and only the newest logs are kept.
2. The GSSCoop version (bottom left of the main menu), and whether they were the host or a client.
3. What they were doing, and whether it happens again the same way.
4. Any other UE4SS mods they run. `mods.txt` is in the zip, but mods dropped into `ue4ss\Mods` without a line there can still load.
5. If it happens again: does it also happen with GSSCoop turned off (`GSSCoop : 0` in `mods.txt`)?

From the other players in the session, the same zip helps. The host's log usually shows what the host sent just before a client crashed.

## Where the files are

| File | Path | Written by |
|---|---|---|
| Crash folder: `UE4Minidump.dmp`, `CrashContext.runtime-xml` | `%LOCALAPPDATA%\GSS2\Saved\Crashes\UE4CC-Windows-<id>\` | the engine's crash handler, for most crashes |
| `crash_<date>.dmp` | `GSS2\Binaries\Win64\ue4ss\` | UE4SS (`[CrashDump] EnableDumping` in `UE4SS-settings.ini`), for a crash the engine's handler didn't take. UE4SS also shows a "Crashdump written to" message box |
| `UE4SS.log` | `GSS2\Binaries\Win64\ue4ss\` | UE4SS. Mod loading and Lua errors |
| `gsscoop-<role>-<time>.log` | `GSS2\Binaries\Win64\ue4ss\Mods\GSSCoop\logs\` | GSSCoop. Flushed after every line, so the last line was written just before the crash |
| Game log | `%LOCALAPPDATA%\GSS2\Saved\Logs\` | the engine, only when the game was started with `-log` |
| Windows dump `GSS2-Win64-Shipping.exe.<pid>.dmp` | `%LOCALAPPDATA%\CrashDumps\` | Windows Error Reporting, only if the player has turned on LocalDumps. Not collected by the script |

`collect-logs.ps1` takes all of the logs, the newest crash folder, the newest UE4SS `crash_*.dmp` (unless it is over 200 MB) and `mods.txt`. It also writes `build.txt`: the installed `release.txt`, the SHA-256 of the installed `main.dll` and whether it matches the release, the UE4SS version, and when each crash file was written. A crash folder written days before the logs belongs to an older crash.

What the zip holds about the player: Steam names and IDs (in the GSSCoop logs), the game's install path, and their hardware (CPU, GPU, memory, Windows version in the crash context). The Windows account folder in text files becomes `%USERPROFILE%`, and the crash context's `MachineId`, `LoginId`, `EpicAccountId` and `UserName` are removed. The minidumps are binary and are copied as they are: thread stacks and the loaded files, with their paths.

## Whose crash is it

Open `CrashContext.runtime-xml` in a text editor:

- `ErrorMessage` is the exception, for example `EXCEPTION_ACCESS_VIOLATION reading address 0x0000000000000000`.
- `PCallStack` is the crashing thread, top frame first, one `<module> <base> + <offset>` per frame.
- `Threads` has every thread; `ThreadName` of the crashed one is usually `GameThread`.
- `Modules` lists every loaded file with its path.

Reading the stack:

- **`main`** is a UE4SS C++ mod. Every C++ mod is a `dlls\main.dll`, so check `Modules`: if `Mods\GSSCoop\dlls\main.dll` is the only `main.dll`, it is GSSCoop. With more than one, open the dump and match the base address (see below).
- **`UE4SS`** frames sit in almost every game-thread stack, because UE4SS hooks `ProcessEvent` and every hooked call passes through it. A `UE4SS` frame alone doesn't mean UE4SS crashed. It did when the top frames are `UE4SS` with no `main` under them, or `UE4SS.log` ends with an error.
- **`GSS2-Win64-Shipping`** is the game. The game has no PDB, so these frames stay as offsets.

The usual cases:

| Stack | Likely cause |
|---|---|
| top frame in `main` | GSSCoop's own code |
| top frames in the game, a `main` frame below them | GSSCoop called into the game with something bad, often a stale `UObject*` or a destroyed actor. Map the first `main` frame |
| game only, no `main` anywhere | could still be GSSCoop: something it wrote earlier (a property, an array, a spawned actor) broke the game later. Read the end of the GSSCoop log, and ask whether it happens without the mod |
| `ErrorMessage` names an assert or `Fatal error` | the engine stopped on purpose; the message says why |

The end of the GSSCoop log tells which system was busy. An `[error]` line in the last seconds, or a sync message about the actor in the stack, is a good lead.

## Symbols for each release

A PDB matches only the exact build it came from. Building the same source again gives a different PDB that the debugger won't load, so the PDB has to be kept at release time.

`package.ps1` writes `GSSCoop-<version>-symbols.zip` next to the player zip: `GSSCoop.dll`, `GSSCoop.pdb` and `release.txt`. Attach it to the GitHub release as its own asset (the updater only downloads `GSSCoop-<version>.zip`) and keep a copy.

0.6.0-beta and earlier have no symbols zip. For those, build the release tag again and load its PDB anyway (WinDbg `.symopt+ 0x40` loads a PDB that doesn't match). Function names are then a hint, not proof: the offsets only line up if nothing in the build changed.

To check that a report matches: `build.txt` says whether the installed `main.dll` is the release build. Its SHA-256 is the `main.dll` line of `release.txt` in the symbols zip. A dev build (`deploy.ps1`, or a `main.dll` copied in by hand) can't be mapped with release symbols.

## Map a GSSCoop offset to a source line

Unzip the release's symbols zip, for example to `C:\symbols\GSSCoop-<version>`. From the crash context alone, take the offset of a `main` frame (`main 0x00007ff867d20000 + 2990e` is offset `0x2990e`) and run `llvm-symbolizer`, which comes with Visual Studio's C++ Clang tools:

```powershell
$sym = "$env:ProgramFiles\Microsoft Visual Studio\18\Community\VC\Tools\Llvm\x64\bin\llvm-symbolizer.exe"
& $sym --obj=C:\symbols\GSSCoop-<version>\GSSCoop.dll --relative-address 0x2990e
```

It prints the function and `file:line`, with any inlined functions above it. Keep `GSSCoop.pdb` in the same folder as `GSSCoop.dll`.

Every frame below the top one is a return address, which points just after the call. Subtract 1 from the offset (`0x2990d`) to get the line of the call itself.

## Open a dump

### Visual Studio

1. Open `UE4Minidump.dmp` or `crash_<date>.dmp` as a file (Ctrl+O). Visual Studio shows the dump summary.
2. *Set symbol paths*: add the folder with `GSSCoop.pdb`, and tick *Microsoft Symbol Servers* for the Windows DLLs.
3. *Debug with Native Only*. The *Call Stack* window shows GSSCoop frames as `main.dll!function() Line N`, and double-clicking one opens the source if the repo is at the same tag.

The debugger finds the PDB by the ID inside the DLL, not by its name, so `main.dll` loads `GSSCoop.pdb`.

### WinDbg

```
.sympath srv*C:\symbols\ms*https://msdl.microsoft.com/download/symbols
.sympath+ C:\symbols\GSSCoop-<version>
.reload /f
.ecxr
kn
lmvm main
```

`.ecxr` switches to the crashing thread's context; `kn` prints its stack. `lm` lists every module with its base address and path, which tells several `main.dll`s apart. `ln main+0x2990e` names the function at an offset. `!analyze -v` gives a summary.

### Game frames

The game has no symbols. Its offsets are from the exe's default base `0x140000000`, so offset `13ff8c0` is address `0x1413ff8c0`, the form `docs/systems/*.md` uses. Look the address up in a disassembler with the shipping exe loaded at that base, or search the docs for nearby function addresses. These addresses change with every game build, so check the build first.
