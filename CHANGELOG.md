# Changelog

All notable changes to this project are documented here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the mod version follows [SemVer](https://semver.org/) (`0.y.z` while in development).

## [Unreleased]

### Added
- CoopProbe Lua research mod with these keys:
  - F5: pawn log
  - F6: test actor spawn
  - F9: arm hosting on the next save load
  - F10: join
- Scripts:
  - `deploy.ps1`
  - `launch-two.ps1` (host/client roles)
  - `net-override.ps1` (EOS P2P off)
  - `check-size.ps1`
- Docs: findings, protocol draft, conventions, architecture, ADR 0001 (custom sync layer).
- GSSCoop C++ mod (milestone 1, untested in game). RE-UE4SS is pinned to v4.0.0, and ENet is pinned to v1.3.18.
  - **Keys:** F7 hosts and F8 joins. Press the same key again to leave.
  - **Keybinds** only react when the game's own window has focus.
  - **Handshake:** checks the protocol version, the map, and whether the session is full.
  - **Host:** relays transforms between clients.
  - **Network:** transforms are sent at 20 Hz.
  - **Puppets:** remote players appear as interpolated cubes.
  - **Config:** `Mods/GSSCoop/config/GSSCoop.ini`, with name, join address, port and feature flags.
- `scripts/build.ps1` builds the mod and runs the off-game unit tests (43 tests: core and ENet loopback).
- `scripts/deploy.ps1` installs C++ mods to `dlls/main.dll` and adds them to `mods.txt`.
