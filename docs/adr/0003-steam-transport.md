# 3. Steam networking next to ENet, through the game's own steam_api64.dll

- **Date:** 2026-12-02
- **Status:** Accepted

## Context

Playing with a friend over the internet on ENet means one side forwards UDP 7777 and the other types an IP address. Most players can't or won't do that.

The game ships Steamworks SDK v155 (`Engine\Binaries\ThirdParty\Steamworks\Steamv155\Win64\steam_api64.dll`), and its native platform service is Steam, so the dll is loaded and a Steam user is logged in while the game runs.

## Decision

- **Transport:** a second `core::Transport` over `ISteamNetworkingSockets` P2P. Valve's relay does the NAT traversal, so nobody opens a port.
- **Joining:** a friends-only Steam lobby carries the host's Steam ID. Friends join through the invite overlay, "Join game" in the friends list, or the `+connect_lobby` argument Steam passes when it launches the game from an invite.
- **Both at once:** by default the host listens on ENet and Steam together (`MultiTransport`). ENet stays for LAN and for two instances on one PC, which one Steam account can't do.
- **No SDK in the repo:** the flat C API is resolved at run time from the dll the game loaded (`GetProcAddress`). Only the few structs, enums and callback ids we use are declared, in our own words, with size checks taken from SDK v155.
- **Threads:** Steam runs callbacks on the engine's thread. We copy them into a queue and handle them on the game thread. Socket status changes also come through a per-socket callback that `poll()` runs on the game thread.

## Consequences

**Good:**
- Invites and "Join game" work like in any Steam game. No port forwarding.
- Nothing extra to install or ship, and no Steamworks license terms to carry in a public repo.

**Bad:**
- Our declarations must match SDK v155. A game update that changes the SDK version needs the exports and struct sizes checked again: the size checks in `platform/steam/SteamTypes.h`, and the `Steamv155` path in `scripts/package.ps1`.
- Steam can't be tested on one PC with one account; it needs a friend or a second account on another machine.
- The game owns Steam's lifetime. If Steam isn't up yet when the mod starts, the mod retries every 2 s and uses ENet meanwhile.
