# Gas Station Simulator Co-op mod

A UE4SS co-op mod for Gas Station Simulator (UE 4.27). The architecture is a custom sync layer (see `docs/adr/0001-custom-sync-layer.md`).

## Rules

- Follow `docs/CONVENTIONS.md`: layout, size limits, C++ style and mod practices.
- **After every large change** (a new feature or module, a refactor, or edits across several files), run `.\scripts\check-size.ps1` and fix any FAIL before calling the work done. It doesn't need to run after small edits.
- Keep `docs/ARCHITECTURE.md`, `CHANGELOG.md` (Unreleased) and `docs/protocol.md` current whenever a change affects them.
- Never edit `external/` (pinned submodules). Never commit game files or dumps.
- UObjects are touched only on the game thread. `core/` never includes UE4SS headers.

## Roadmap

- **Board:** the Trello board "GSS Co-op Mod — Seamless Co-op Roadmap" at https://trello.com/b/lEBzkBfP (id `6b0e96f24f739dd56c8bc23f`).
  - Lists are grouped by system (Customers, Shop, Fuel, ...). Labels show priority (P0/P1/P2) and kind.
- **Where to start:** check Up Next and In Progress before starting work.
- **Keep it current:** move cards to Done when finished, and add cards for newly discovered work.

## Paths

- **Game:** `D:\SteamLibrary\steamapps\common\Gas Station Simulator`. The exe and UE4SS are in `GSS2\Binaries\Win64\`.
- **Saves/config:** `%LOCALAPPDATA%\GSS2\Saved\`
- **Probe logs:** `GSS2\Binaries\Win64\ue4ss\Mods\CoopProbe\probe-<role>.log`
