# Conventions

These are the rules for this repo. They're kept short on purpose, and the sources are at the bottom. If a rule gets in the way, change this file in the same commit, with a reason.

## 1. Layout

The layout follows [Pitchfork](https://github.com/vector-of-bool/pitchfork), with headers *merged* next to their sources. The mod is a DLL with no public API, so a separate `include/` would add nothing.

```
external/            third-party code as git submodules. NEVER edited here.
  RE-UE4SS/          pinned to the tag matching the installed UE4SS.dll (ABI!)
  enet/
mod/common/          static lib GSSCommon shared by all C++ mods: clock, window focus, INI helpers.
                     No UE4SS includes. Included as "common/Platform.h", "common/Ini.h".
mod/GSSCoop/         UE4SS C++ mod (shipped)
  src/dllmain.cpp    entry point only (start_mod / uninstall_mod, CppUserModBase subclass)
  src/core/          pure logic: protocol encode/decode, interpolation, session state.
                     Plain structs in, plain structs out. NO UE4SS / Unreal includes.
    protocol/        wire format: messages, encode/decode
    session/         handshake, relay, actions, world transfer
    sync/            per-system bookkeeping (money, stock, locks, customers, entities)
    update/          the updater's pure parts: versions, the releases list, zip reading, which files to replace
  src/net/           ENet and Steam transports, the network thread. No UE4SS includes.
  src/platform/      config (GSSCoop.ini), save files. No UE4SS includes.
    steam/           the Steamworks flat API, resolved at run time
    update/          the updater: WinHTTP, SHA-256, swapping the mod's files in, its worker thread
  src/game/          everything that touches UObjects. CoopController and SyncSystems sit at the top.
    engine/          UE4SS helpers every system uses: hooks, ProcessEvent calls, logging, entities, spawning
    session/         network stack, joining, save transfer
    players/         the local player and remote puppets
    customers/       customer sync
      replicas/      client copies of the host's customers and cars
    economy/         money and the clock
    shop/            shelves, warehouse, registers, station locks
    ui/              pause guard, main menu buttons, Co-op tab
      hud/           the in-game overlay: status bar, toasts, player list, name tags
mod/GSSTracer/       UE4SS C++ research mod: function-call tracer (not shipped)
mod/tests/           one off-game test executable for every mod's pure code (no UE4SS)
mod/CoopProbe/       Lua research mod (spike tooling, dumps; not shipped)
scripts/             deploy, launch, checks (PowerShell)
docs/                see "Docs" below
research/            local-only dumps/notes from the game (git-ignored)
```

**Dependency direction:** `game -> net -> core`, and `game -> platform -> common`. `core` depends on nothing. Code needed by more than one mod goes in `mod/common`; never copy it between mods. Only `game/` may include UE4SS headers. This keeps most logic unit-testable without launching the game ("functional core, imperative shell").

**Subfolders:** the top-level folders above are layers. Inside a layer, folders may nest as deep as the code needs (`game/customers/replicas/`).
- **When to split:** split a folder once it passes about 20 files, or sooner when a group clearly belongs together. Group by game system (matching the Trello lists where one fits) or by role (`engine/`), never by kind of file.
- **Earn the folder:** a subfolder should hold at least 3 files. Code used by several subfolders moves up to their common parent or into `engine/`.
- **Same layer rules:** a subfolder follows its layer's include rule (`core/sync/` still includes no UE4SS).
- **Namespaces don't follow subfolders.** Everything in a layer stays in that layer's namespace (`gsscoop::game`), so moving a file never changes code.
- **Not split:** `mod/tests/` stays flat, one `test_<unit>.cpp` per unit, and the research mods are small enough to stay flat.
- When files move, update the CMake lists (grouped by folder), `docs/ARCHITECTURE.md` and any doc that names the old path in the same commit.

## 2. Size limits

Count non-blank lines. **warn** means look at it in review. **fail** means split the file before committing.

| Kind | File warn / fail | Function warn / fail |
|---|---|---|
| `.cpp` | 400 / 800 | 40 / 80 |
| `.h` / `.hpp` | 250 / 500 | n/a |
| `.lua` | 300 / 600 | 50 / 100 |
| `.ps1` | 200 / 400 | 60 / 120 |
| `.md` | 400 / 800 | n/a |

- **File lengths are checked by script:**
  ```powershell
  .\scripts\check-size.ps1
  ```
  It exits non-zero on any FAIL.
- **When to run it:** after every *large* change, meaning a new feature, a new module, a refactor, or anything touching several files. It doesn't need to run after one-line edits.
- **Function lengths** are a review rule. Google suggests splitting functions over about 40 lines, and the C++ Core Guidelines say about 60 lines or "fits on a screen".
- **Exceptions** go in `scripts/size-allowlist.txt` as `path<TAB>reason`. Don't raise the limits.
- **Not checked:** `external/`, `build/`, `research/` and generated files.
- **Consistency:** `.\scripts\check-repo.ps1` checks what has to agree across files: the protocol and mod versions, the protocol message table, the CMake lists, the include rules from section 1, the characters from section 3, README settings against `Config.cpp`, the README's game build against `GameBuild.h` and the installed game, line endings and clang-format. Run it with `check-size.ps1`. It exits non-zero on any FAIL, clang-format differences included; commit messages already pushed are WARN unless `-Strict`.

## 3. C++ style

- **C++20 and MSVC.** Formatting comes from `.clang-format` (Microsoft base: 4 spaces, 120 columns, Allman braces).
- **Files:**
  - One main class per file, as a matching `Foo.h` / `Foo.cpp` pair.
  - File names in `PascalCase`, without Unreal's `F`/`U`/`A` prefixes (Unreal rule).
  - Use `#pragma once`.
  - A class may spread over more than one `.cpp` when its file passes the warn line, named for the part (`CoopJoin.cpp` holds `CoopController`'s joining). Prefer moving a part into its own class first.
- **Includes:** project headers are included by their path from the mod's `src/` (`"game/engine/Log.h"`). The exceptions are the file's own header and headers in the same folder, which use the bare name.
- **Naming:**
  - Types are `PascalCase`.
  - Functions and methods are `snake_case`, matching the UE4SS API we call all day.
  - Members are `m_name`.
  - Constants are `k_name`.
- **Namespaces:** everything lives in `namespace gsscoop` (`gsscoop::core`, `gsscoop::net`, `gsscoop::game`).
- **Threading rule:** UObjects are touched **only on the game thread** (inside UE4SS game-thread callbacks).
  - The network thread talks to the game thread only through the message queues in `core/`/`net/`.
  - Never hold a `UObject*` across frames without re-validating it.
  - Filter what `FindAllOf` returns with `live_actor()` (or a check that also rejects pending kill). It still lists destroyed actors until garbage collection, after their weak pointers are already null.
- **No exceptions across the DLL boundary.** Hook callbacks catch everything and log.
- **Comments:** only where the code can't say it: a workaround, an engine quirk, a threading rule, a non-obvious why. Short and plain.
  - No comments that restate the code, no section banners (`// ---- Foo ----`), no usage examples or essays at the top of headers.
  - No references to the roadmap, cards, tickets or "for now" plans. That belongs in Trello or the docs.
- **Plain characters:** no arrows, em dashes, box drawing or emoji in code, scripts or commit messages. Docs (`*.md`) are exempt.

## 4. Mod practices

- **Never commit game files.** That covers paks, extracted assets, UE4SS dumps, `.usmap` files and save files (see `.gitignore`). `docs/findings.md` holds names and notes, never dumped content.
- **Two version numbers:**
  - The **mod version** uses SemVer `0.y.z` (anything may change in 0.x). It lives in `mod/GSSCoop/src/core/Version.h` and `CHANGELOG.md`.
  - The **protocol version** is an integer `k_protocol_version`, bumped on *any* wire-format change. The handshake rejects a mismatch with a readable message.
- **Compatibility:** README keeps a table of mod version, game build ID, UE4SS version or commit, and protocol version.
- **Config:**
  - One INI file, `Mods/GSSCoop/config/GSSCoop.ini`, generated with defaults and comments on first run.
  - Settings are for players: plain names grouped by what they affect (`[Connection]`, `[Sharing]`, `[Game]`, `[Screen]`, `[Debug]`), `on`/`off` switches, and a one-line comment each. Never `#ifdef`.
  - Renaming a key needs an entry in `Config.cpp`'s rename table, so existing files keep their values.
- **Logging:**
  - The C++ prefix is `[GSSCoop/<subsystem>]`, for example `[GSSCoop/net]` or `[GSSCoop/game]`.
  - The Lua prefix is `[CoopProbe:<role>]`.
- **Fail soft:**
  - If a hook, class or UFunction can't be found, log **one** clear error, disable that feature, and keep the game running.
  - Never crash the host game on purpose. Never `assert` on game state.
- **Keybinds fire in every running instance, focused or not** (we found this the hard way in CoopProbe). Key handlers check that their own game window has focus.

## 5. Docs

| File | Purpose |
|---|---|
| `README.md` | For players first: what it is, install/uninstall, hosting and joining, what syncs, compatibility table, troubleshooting. A short contributors section links to the docs below |
| `docs/BUILDING.md` | Building, testing, checks and packaging |
| `docs/RESEARCH-TOOLS.md` | Dumps, FModel, GSSTracer and CoopProbe |
| `docs/GAME-UPDATE.md` | Checklist for a new game build |
| `CHANGELOG.md` | [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), with an `Unreleased` section on top |
| `docs/ARCHITECTURE.md` | Codemap and invariants ([matklad style](https://matklad.github.io/2021/02/06/ARCHITECTURE.md.html)): name the files, don't link them; keep it short |
| `docs/CONVENTIONS.md` | This file |
| `docs/protocol.md` | Wire format. Update it together with `k_protocol_version` |
| `docs/findings.md` | What we learned about the game's internals, and spike results |
| `docs/adr/NNNN-title.md` | [Nygard-style ADRs](https://cognitect.com/blog/2011/11/15/documenting-architecture-decisions) (Context / Decision / Consequences), only for hard-to-reverse decisions. Superseded, never deleted |

## 6. Git

- **Commits:** small, focused, imperative subject ("Add ENet host session").
- **Submodules:** `external/` submodules are pinned. Updating one gets its own commit, plus a README compatibility-table update.
  - The UE4SS submodules use SSH URLs. Clone over HTTPS with:
    ```
    git -c url."https://github.com/".insteadOf="git@github.com:" submodule update --init --recursive
    ```
  - `Re-UE4SS/UEPseudo` needs a GitHub account linked to Epic Games, with the EpicGames org invite accepted.

## Sources

- Google C++ Style Guide: https://google.github.io/styleguide/cppguide.html
- C++ Core Guidelines F.3: https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines#Rf-single
- Unreal coding standard: https://dev.epicgames.com/documentation/en-us/unreal-engine/epic-cplusplus-coding-standard-for-unreal-engine
- ESLint `max-lines` (default 300): https://eslint.org/docs/latest/rules/max-lines
- clang-tidy readability-function-size: https://clang.llvm.org/extra/clang-tidy/checks/readability/function-size.html
- Pitchfork: https://github.com/vector-of-bool/pitchfork
- UE4SS C++ mods: https://docs.ue4ss.com/guides/creating-a-c++-mod.html
- Nexus file guidelines: https://help.nexusmods.com/article/28-file-submission-guidelines
- SemVer: https://semver.org/
- BepInEx config pattern: https://docs.bepinex.dev/articles/dev_guide/plugin_tutorial/4_configuration.html
