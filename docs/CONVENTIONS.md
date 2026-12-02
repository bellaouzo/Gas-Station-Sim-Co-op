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
  src/net/           ENet transport and network thread. No UE4SS includes.
  src/platform/      GSSCoop config (GSSCoop.ini). No UE4SS includes.
  src/game/          everything that touches UObjects: hooks, pawn sampling, puppets.
mod/GSSTracer/       UE4SS C++ research mod: function-call tracer (not shipped)
mod/tests/           one off-game test executable for every mod's pure code (no UE4SS)
mod/CoopProbe/       Lua research mod (spike tooling, dumps; not shipped)
scripts/             deploy, launch, checks (PowerShell)
docs/                see "Docs" below
research/            local-only dumps/notes from the game (git-ignored)
```

**Dependency direction:** `game -> net -> core`, and `game -> platform -> common`. `core` depends on nothing. Code needed by more than one mod goes in `mod/common`; never copy it between mods. Only `game/` may include UE4SS headers. This keeps most logic unit-testable without launching the game ("functional core, imperative shell").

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

## 3. C++ style

- **C++20 and MSVC.** Formatting comes from `.clang-format` (Microsoft base: 4 spaces, 120 columns, Allman braces).
- **Files:**
  - One main class per file, as a matching `Foo.h` / `Foo.cpp` pair.
  - File names in `PascalCase`, without Unreal's `F`/`U`/`A` prefixes (Unreal rule).
  - Use `#pragma once`.
- **Naming:**
  - Types are `PascalCase`.
  - Functions and methods are `snake_case`, matching the UE4SS API we call all day.
  - Members are `m_name`.
  - Constants are `k_name`.
- **Namespaces:** everything lives in `namespace gsscoop` (`gsscoop::core`, `gsscoop::net`, `gsscoop::game`).
- **Threading rule:** UObjects are touched **only on the game thread** (inside UE4SS game-thread callbacks).
  - The network thread talks to the game thread only through the message queues in `core/`/`net/`.
  - Never hold a `UObject*` across frames without re-validating it.
- **No exceptions across the DLL boundary.** Hook callbacks catch everything and log.
- **Comments:** only where the code can't say it: a workaround, an engine quirk, a threading rule, a non-obvious why. Short and plain.
  - No comments that restate the code, no section banners (`// ---- Foo ----`), no usage examples or essays at the top of headers.
  - No references to the roadmap, cards, tickets or "for now" plans. That belongs in Trello or the docs.

## 4. Mod practices

- **Never commit game files.** That covers paks, extracted assets, UE4SS dumps, `.usmap` files and save files (see `.gitignore`). `docs/findings.md` holds names and notes, never dumped content.
- **Two version numbers:**
  - The **mod version** uses SemVer `0.y.z` (anything may change in 0.x). It lives in `mod/GSSCoop/src/core/Version.h` and `CHANGELOG.md`.
  - The **protocol version** is an integer `k_protocol_version`, bumped on *any* wire-format change. The handshake rejects a mismatch with a readable message.
- **Compatibility:** README keeps a table of mod version, game build ID, UE4SS version or commit, and protocol version.
- **Config:**
  - One INI file, `Mods/GSSCoop/config/GSSCoop.ini`, generated with defaults and comments on first run.
  - Feature flags go in a `[Features]` section, never `#ifdef`.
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
| `README.md` | What it is, install/uninstall, compatibility table, quickstart |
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
