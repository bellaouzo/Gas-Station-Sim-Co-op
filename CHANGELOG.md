# Changelog

All notable changes to this project are documented here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the mod version follows [SemVer](https://semver.org/) (`0.y.z` while in development).

## [Unreleased]

### Added
- **Mail read state:** mail read on the PC by any player is read for everyone, and the new mail notification clears. Protocol 31 (`MailRead`, `MailOpened`), `CopyHostValues`.
- **Wall paint:** painting a wall, plain, metallic or wallpaper, shows for everyone, and joiners get the current colours. Protocol 31 (`WallPaint`, `WallPainted`), `ShareBuilding`.
- **Placing shelves and decorations:** placing, moving and storing shelves and decorations shows for everyone; a client's placing is done by the host, and joiners get the layout. Protocol 31 (`PieceSpawn`, `PieceMove`, `PieceGone`, `PiecesSynced`, actions 130 to 132), `ShareBuilding`.
- **Tool use:** other players see a tool move when it's used, with a sweeping body animation for the broom. Long tools stand working end down. Protocol 31 (`ToolCarry` use fields).
- **Host tools tab (testing):** a searchable "Host tools" tab in the UE4SS window for the host: money, popularity, products, tools, building levels, unlocks, fuel, customers and events, the clock, going to a player, and restoring a backed-up save. Off by default (`[Debug] HostTools`); `launch-two.ps1` turns it on. `[Debug] HostToolsBackup` names the save backup the restore row puts back.
- **Shared fuel tank:** the gas station's fuel tank is one tank on the host. A client fuelling a car drains it for everyone, and a tanker's pour fills it for everyone. A client can turn the tank's valve for the host's tanker. Setting `ShareFuelTank`, on by default. Protocol 31 (`TankLevel`, `TankDelta`, action 14).
- **Shared deliveries:** the host's products truck can be unloaded by anyone. Doors open for everyone, and the first player to click the crate gets the pallet, so the goods reach the shared warehouse once. A client's own order is sent to the host and comes with its next truck, or goes straight into the warehouse after 90 s. Protocol 31 (`DeliveryTruck`, `TruckDoor`, `PalletDone`, `DeliveryOrder`, action 20).
- **Carried pallets show for everyone:** a player carrying a delivery pallet is seen carrying it on the other screens. Protocol 31 (`PalletCarry`).
- **Clients' fuel orders arrive:** a client's own fuel order goes to the host and comes with its next tanker, or straight into the station tank after 90 s. Protocol 31 (`FuelOrder`).
- **Trucks come for clients' orders:** the host now sends the products truck or tanker for a client's order, the way its own PC order does, instead of only adding the goods to its pending order. The 90 s fallback stays for when no vehicle comes.
- **Client PCs show deliveries:** a client's office PC shows the host's products truck and tanker on the road, from the moment the host queues them until they are unloaded or have poured. Protocol 31 (`DeliveryComing`).
- **Tanker hose on clients:** a client sees the host's tanker put its hose into the station tank and hears the pour, and someone joining mid-pour sees it too. Protocol 31 (`TankerHose`).
- **Doors, levers and switches:** the warehouse door lever and side door, the open sign, the car wash levers and the sewer doors and switches follow the host. A client's click is made in the host's game, so the host's delivery truck drives into the warehouse when a client opens it. Setting `ShareDoors`, on by default. Protocol 31 (`WorldToggles`, action 30).
- **Shared quests:** clients follow the host's quest lines, objectives and counts. A client's own progress on a player objective goes to the host, and quest rewards are paid once, by the host. Trash objectives count once, whoever cleans. Protocol 31 (`QuestState`, `QuestReport`).
- **Shared trash and dirt:** litter, footprints and full trash bags are the host's, and cleaning one up on any machine removes it everywhere. A joiner gets the host's current mess, and trash in hand shows for everyone. Protocol 31 (`LitterSpawn`, `LitterGone`, `LitterAnnounce`, `LitterSynced`, action 40).
- **Sandstorms on clients:** the host's sandstorm now runs on clients too, and its sand ruins appear and go in the same places. A joiner gets a storm already running. Protocol 31 (`GameEvents`, `RuinState`).
- **Decorations and campers bought through the host:** a client's decoration or camper purchase is checked and paid by the host, so the same one can't be paid twice. Protocol 31 (actions 70 and 71).
- **Tools in other players' hands:** the tool a player holds shows in their character's right hand on everyone's screen, with bags and other animated tools animated. Protocol 31 (`ToolCarry`).
- **Trunk loot on clients:** the trunks of the host's cars hold the same loot for clients, and each trunk can be looted once, by whoever opens it first. Protocol 31 (`TrunkLoot`, actions 80 and 81).
- **Shared trash bins and graffiti:** a bin shows the same fill on every machine and can only be emptied once, and graffiti looks the same for everyone and goes for everyone when a wall is painted over. Protocol 31 (`BinState`, `BinFill`, action 100, the graffiti look in `LitterSpawn`).
- **Warehouse side door key:** a client holding the key unlocks the locked side door for everyone, not just the host. Protocol 31 (action 30's unlock flag, `WorldToggles` row 7).
- **Refused orders say so:** a client ordering while the host's delivery truck is on the road now gets an on-screen message.
- **Station stats:** the host's register, fuel and garage earnings, fuel spent, money earned and spent, and the throw record show for everyone, and what a client does counts in the host's totals once. A client's own stat counters (register, lockpicking, painting, decorations bought) also count on the host, so its challenges see them. Setting `ShareStats`, on by default. Protocol 32 (`StationTotals`, `StationChanges`, `StatAdded`).
- **Logging by part:** `[Debug] ExtraLogging` takes a list of parts, such as `shelves,warehouse,locks`, as well as on and off. Shelves, the warehouse and station locks log every change they send, receive and apply.
- **State dump:** "Write state to log" in the Co-op tab, or Shift+F6, writes the session, hooks, entity table, locks, customers, staged checkouts, pending stock and unanswered actions to the log.
- **Network counters:** the Co-op tab's Network section shows packets and bytes in and out per message type, and failed sends. A failed send is now logged.

### Changed
- **Layout checks:** property reads use cached accessors checked against the game's layout. At session start checkout, shelves, the warehouse, the clock, mail and wall paint check the properties they use; if a game update changed one, the feature logs one error and turns off instead of writing to the wrong memory. A client's register checkout no longer writes a basket when the product layout has changed.
- **Quieter logs:** the register and fuel investigation output only appears with `checkout` or `fuel` extra logging, and the fuel cap hooks only run in a session. Each log starts with the mod version, protocol and role, and logs the game build once Steam is up.
- **README:** rewritten for players first, with install, hosting and joining, saves, settings and troubleshooting up front. Build steps moved to `docs/BUILDING.md` and the research tools to `docs/RESEARCH-TOOLS.md`.
- **Fixed after the 2026-12-04 test:** trash bins show the host's fill without emptying the bags in them; a client behind the host's quest catches up instead of waiting; a sandstorm the host ends also ends for clients; an addon map that comes with a building upgrade is no longer reported as a client purchase; the host tools restore reloads the game's save list and loads the restored save.
- **Fixed after the second test:** trash bins are shared again (they were skipped as pieces being placed); a storm the host ends is removed on clients at once; a wall repaint is sent once when finished, never back to the painter, and paint wear no longer resets walls; placed shelves and decorations are found by whether they are held or moving instead of the game's ghost flags, and trash bins moved with the hammer are followed too.
- **Fixed after the third test:** loading a save no longer removes its customers and leaves their cars empty at the pumps (the cleanup of saved player characters caught every customer, since customers share the player looks' base class); long throws into a bin are counted; bins redraw their fill level when the host's level is applied; a client emptying a bin with the trash bag empties it for everyone.
- **Fuel fills by clients are checked:** a client's fill now reports the litres it pumped, and the host caps the money at twice the litres times its own fuel price. The host logs both figures. Protocol 31.
- **Code formatting:** every source file now follows `.clang-format`, and `check-repo.ps1` fails on any difference.

### Fixed
- **Saves made while a client carries something:** a save the host made while a client carried a delivery pallet lost the pallet's goods, and products in a client's hand were saved floating where the hand was. The host now saves again once clients have put everything down.
- **Pallet lost at session end:** when the host ended the session while a client carried a delivery pallet, the goods were lost; they now go into the host's warehouse.
- **Fuel delivery notification on clients:** the "Fuel delivery next to [STATION]" side notification now shows on clients while the host's tanker waits at the station tank, and goes when the pour ends.

## [0.2.0-alpha] - 2026-12-04

Customers are now shared: clients see and serve the host's customers and cars. Products in hand, building upgrades and bought areas, fuel prices, popularity and other players' pump nozzles sync too, and money no longer doubles on join. Leaving or losing the host goes back to the main menu with your saves restored, settings use plain names, and joining shows its progress on the main menu. Protocol 30, so every player needs 0.2.0-alpha.

### Changed
- **Sync systems share one interface:** every synced system is a class on one list, takes the messages it registers for (checked for direction), and sends through one outbox. Shelves and the warehouse share their stock logic. Nothing changes on the wire.
- **Players don't look like customers:** other players are shown with a character the game never uses for an NPC, read from the game's own NPC lists, so a stuck customer can't be mistaken for a player.
- **Price signs show the price in use:** every player's fuel price signs are redrawn whenever they show something other than the price customers pay. Before, a client's sign kept the old price after the host changed it.
- **Easier to read menu status line:** the line under the co-op buttons on the main menu (join progress, why a session ended, problems) now looks like the in-game toasts: larger near-white text on a dark panel, with a coloured bar on the left for its kind (orange for progress, yellow for warnings, red for errors). The toasts and the menu line share one set of colours.
- **Leaving a session as a client** now goes back to the main menu, as when the host leaves, instead of staying alone in the host's world. Quick load (F9) stays blocked until then. This closes a gap where loading after leaving could pick up an autosave of the host's world as your own.
- **Fresh world for joiners:** the host saves its world (like F5) right before sending it, so items moved or shelved since the last autosave are where they are now on the joiner, instead of lying at their old spot (picking one up made a duplicate). Each join uses one of the host's autosave slots.
- **Shared customers by default:** a joined client now shows and serves the host's customers instead of spawning its own, with no setting to change.
- **Readable settings:** `GSSCoop.ini` now uses plain names grouped under `[Player]`, `[Connection]`, `[Sharing]`, `[Game]`, `[Screen]` and `[Debug]`, with `on`/`off` switches and a line explaining each one. A file from an earlier version is moved to the new layout on the next start with its values kept, and the old file stays as `GSSCoop.old.ini`.
  - `Transport=ENet` is now `Method=Direct`, and `JoinAddress` is `HostAddress`.
  - `SuppressClientLogic` is gone: `ShareCustomers` now decides whether clients show the host's customers. The old `2` becomes `[Debug] AlwaysHideOwnCustomers=on`.
- Wire messages can list their fields once (`k_fields`) instead of having a hand-written encoder and decoder. Every message except `Hello` and `Welcome` uses it now; the bytes on the wire are unchanged.

### Added
- **Other players' pump nozzles:** a nozzle another player picks up now moves with them for everyone, hose included, sits in the car's fuel cap while they fuel, and goes back to the pump when they put it down or leave. Visual only. Protocol 30 (`NozzlePose`).
- **Clients can change the fuel price:** Set price and Reset on a price board now work for clients too. The host's board applies the change, so the pumps close and reopen only in the host's game, and the new price reaches everyone. Protocol 30 (action 13).
- **Steam names:** name tags and the player list show each player's Steam name. A name set in `[Player] Name` still wins; leaving it at `Player` uses the Steam name.
- **Join progress on the main menu:** joining from the menu now shows a status line under the co-op buttons: looking for the room or friend, connecting, downloading the host's world with a percentage and size, and loading it. Problems stay there for 20 s. While a join runs the other co-op buttons are hidden, so a second join can't start, and a Cancel button stops it until the world starts loading. A Steam lookup that never answers gives up after 30 s.
- **Products in hand, dropped and thrown:** a shop product another player takes off a shelf or out of stock, carries, drops or throws now shows for everyone, moving with them and landing where it lands on their screen. Anyone can pick it up again, only one player can hold it at a time, and putting it on a shelf removes it everywhere. Trash, tools and the pallet are not included yet. `[Sharing] ShareItems`, protocol 27.
- **Shared upgrades and bought areas:** building upgrades from the PC tech tree now happen in the host's game. A client's click asks the host, which checks and pays with the game's own rules from the shared wallet, and every player gets the new level, its sublevels and the cutscene. Sectors, decorations and campers bought on the PC show for everyone. A joining player gets the host's current levels, bought maps and their sublevels, even ones bought since the host's last save. The garage car lift and computer are now shared entities. `[Sharing] ShareBuilding`, on by default. Protocol 28 (actions 10 to 12).
- **Generic sync tables:** game values and events that need no logic of their own can now be shared by adding a row to a table instead of writing a module. The field mirror copies the host's property values to everyone (`[Sharing] CopyHostValues`), and call forwarding repeats the host's function calls in everyone's game (`[Sharing] RepeatHostEvents`). The first rows are the host's fuel prices, copied and repeated. Protocol 24.
- **Shared popularity:** clients take the host's popularity (`RenownPopularity.RenownProgress`, `RenownLevel`) through the field mirror. Protocol 25.
- `scripts\package.ps1` builds the mod and zips a ready-to-install `Win64` folder (UE4SS, its stock mods, GSSCoop, and the game's `steam_api64.dll` with a `steam_appid.txt` so the exe also starts outside Steam; no other game files, dumps, logs or your settings) to `GSSCoop.zip` on the Desktop, to send to other players.
- Research tooling:
  - `scripts\dump-game.ps1 -Full` also writes the UHT headers and the Blueprint call lists, tries to load every asset first, and puts the UE4SS settings back afterwards.
  - GSSTracer writes one file per loaded Blueprint class listing the functions each of its functions calls and the properties it touches (Insert in game, or armed by `-Full`).
  - `scripts\check-hooks.ps1` checks every game path in the mod and every `Class:Function` in `docs/systems/` against the dumps and traces.
- **Per-instance log files that survive a relaunch:** each game instance writes its GSSCoop lines to `Mods/GSSCoop/logs/gsscoop-<role>-<start time>.log` (the process id without `GSSCOOP_ROLE`), starting with the mod version, role and date. The newest 20 are kept. The old `gsscoop-<role>.log` was overwritten on every start. `collect-logs.ps1` includes the folder.
- **Two-instance smoke test:** `scripts\smoke-test.ps1` starts a host and a client that connect by themselves, then checks both logs and prints PASS or FAIL. `launch-two.ps1 -Auto` does the same without the check. Behind it is `GSSCOOP_AUTO=host`, `join` or `join:<address>`, which makes an instance host from its latest save or join from the main menu once.
- **Separate client saves in the two-instance rig:** `launch-two.ps1` (and so `smoke-test.ps1`) starts the client with the engine's `-saveddirsuffix=Client`, so it saves to `%LOCALAPPDATA%\GSS2\Saved_Client` and its save guard can no longer back up or restore the host's saves. The first run copies the host's saves and settings there. The mod now follows the same flag when it finds the save folder.
- `docs/systems/ADDING.md`: the steps for adding a synced system, and `scripts\new-system.ps1`, which writes the skeleton files for one.

### Fixed
- **A player's character stayed behind in the save:** the game saved other players' characters like customers, so a save loaded later (solo too) had one standing where a player last was. Saves now leave them out, and loading a save removes any that an older save still has.
- **Checkout results from the wrong player:** the host now pays a client's checkout or fuel result only if that client holds the customer's Serve claim, or nobody does and no other player's character is serving it. Before, any client's result was paid and wiped the claim, so with three or more players a client whose Serve was refused could finish a customer another client was still serving.
- **Customer traffic:** the host now sends a customer's or car's position only when it moves or its state changes, plus once a second, instead of every customer and car 20 times a second. A joining player still gets every position at once. That stream was about 90% of all traffic. The host also stops sending them while nobody is connected, and no longer sends a client's carried items back to it.
- **Client frame time with many customers:** a client's copies of the host's customers and cars are no longer moved, re-animated and given a velocity every frame when nothing changed, joining a busy station spawns them a few per frame instead of all at once, a customer or car class that can't be loaded isn't loaded again (a blocking load) every 2 s until the next map, and the sweep for the client's own customers slows to every 10 s after the first 10 s.
- **Shelf counts after a refused change:** when the host can't apply a client's shelf change (a product it hasn't loaded, a count it can't read or set), it now sends the client its own count, so the client's shelf snaps back instead of staying different until that product next changes. Counts can't overflow any more. A host shelf update on a client is applied to that shelf alone on the next tick, instead of forcing every shelf to be read again.
- **Co-op HUD in solo play:** the overlay no longer sets up its canvas every frame when it has nothing to draw.
- **Full session found out late:** a player joining a full session is now told so before downloading the host's save, instead of after loading it.
- **Warehouse counts after a refused change:** like shelves, a warehouse change the host can't apply is answered with the host's count. Shelf and warehouse changes larger than 100000 are refused as invalid.
- **Steam connections:** a reliable message that Steam can't send (its buffer full) now drops that player with a clear reason instead of silently leaving them out of step, and each connection's send buffer is 2 MiB instead of 512 KiB so a join has room. A tick's Steam messages are now sent together at the end of the tick instead of one packet each.
- **Oversized ENet packets:** packets are capped at 256 KiB (the largest real message is a 60 KB piece of the save). Before, a peer could make the host set aside up to 32 MiB before saying hello.
- **Continue clicked by hand during a join:** clicking the menu's Continue yourself while a join was loading the host's world made the join give up 20 s later and put your own saves back while the host's world was loaded, so later autosaves went into your real save list. The join now carries on, and going back to the menu while the host's world loads ends the join cleanly.
- **Host customer leaving mid-checkout:** a client's checkout or fill of a host customer that leaves part-way now ends cleanly (checkout cancelled, fill stopped, nozzle back) instead of carrying on with a removed customer.
- **Losing a station to another player:** a player who starts a register or pump in the same moment as another and loses has their checkout cancelled, fill stopped or nozzle put back. The host only puts the nozzle back, and its result is ignored as before.
- **Joining by host name:** the name in `HostAddress` is looked up on the network thread, so a slow lookup no longer freezes the game, and a name that can't be found says "Could not find host '...'".
- **Hooks after a map load:** Blueprint hooks are dropped before each map load and found again after it, and a hook is skipped if its function has been freed, so a new function at the same address can't fire the wrong hook.
- **Game calls by name were slow:** `FunctionCall` looked up the function and each parameter by name on every call, in code that runs every frame (customer copies, the HUD, the pause guard, the wallet). Lookups are now cached per class.
- **Popularity on the client's HUD:** the client's popularity number now redraws when the host's changes, for example when a fuel price change sends queued customers home. Before, the value was copied but the HUD kept showing the old one. After copying, the client calls `GSSGameState:UpdateHappyAngry` with a count of 0, which changes nothing but sends the HUD the current value. A field mirror entry's update function is now given as a full path and can live on another class.
- **Host leaving:** when the host stops hosting, goes to the main menu, loads another save, closes the game, crashes or loses its connection, every client now gets a message saying so ("The host left the game", "The host closed the game", ...) and goes back to the main menu with its own saves back in place. Before, a client was left alone in its copy of the host's world. The host now says goodbye before closing (`Goodbye`, protocol 29), a client over Steam stays in the host's lobby and treats the host leaving it as the host leaving, and Steam connections are dropped after 10 s without an answer on both sides. A client that closes its game also says goodbye, so its character leaves the host's world at once.
- **Room code box:** the main menu's room code box now uses the menu's own font, white text and dark fill instead of the engine's default grey box. Pressing Enter and clicking Join at once no longer starts two joins.
- **Host customer served by a client:** while a client checks out one of the host's customers, the host's game now marks that customer as served by the client's character (`TaskBase:StartAssistant`), and clears it again if the checkout stops without paying or the client leaves. The same goes for a client fuelling a host customer, while the nozzle is out. Before, the host's copy just waited in the queue, so the host or a cashier employee could take it and the client's result was then ignored. This is the first use of the generic actions (action 1, Serve). Protocol 26.
- **Host-only logic on clients:** a client showing the host's customers no longer rolls its own tourist bus, graffiti or sandstorm events, or its own loot in the trunks of the host's cars (looted money went into the shared wallet). Exit points no longer destroy the client's copies of the host's cars, which then flickered back until the host's car left. A client can no longer apply or reset a fuel price either: that closed its pumps and sent the host's customers home on its screen.
- **Employees at the register:** the host no longer reports a customer an employee is serving as served by the host player. It still ignores a client's checkout of that customer, so it isn't paid twice; only the host player or an employee serving it blocks a client's result now.
- **Shared wallet on join:** a client now reads its own player's wallet (not the first or a dying player state it finds), keeps a host balance it couldn't apply yet and applies it once the wallet reads, and doesn't report wallet changes before it has joined. These are the likely causes of a client's wallet showing double the host's after joining.
- **Money doubled when a player joined:** a session started as soon as the player existed, about a second before the game had applied the save. The client's wallet read 0, then the save's money arrived and was reported to the host as a sale, so every join added the client's whole balance to the shared wallet. Hosting and joining now wait until the game says the save has finished loading (`GSSGameInstance.bIsGameLoading`, at most 30 s). The same gap also let the save's clock overwrite the host's time on a joining client.
- **Station upgrades mid-session:** the host now shares station actors that appear after the session started (upgrade sublevels) or whose sublevel loads again, and a shelf that appears late sends its contents to players already joined. A client still sees them only if its game has the same sublevel loaded, since upgrades themselves aren't synced yet.
- **Quick load while joined:** F9 does nothing on a joined client. It loaded the newest save, which left the host's world.

## [0.1.0-alpha] - 2026-12-02

First alpha. The base works: hosting and joining over Steam (invite or room code) or a direct address, loading the host's station on join, shared money, time, shelves, warehouse and station locks, and the in-game HUD. It hasn't been tested widely, and customers, orders, held items, fuel, employees and building aren't fully synced yet (see the README).

### Fixed
- **Continue after a crash:** leftover saves from a crashed co-op session no longer make Continue load a blank world: after the mod puts your saves back, the game reads its save list again.
- **Customer movement at a busy station:** the host now sends customer and car positions in packets of at most 40, so a large crowd no longer turns them into reliable fragments that can stall player movement, and customers past the 255th are no longer left frozen.
- **Walk-in customers:** a client showing the host's customers now also shows the ones that arrive on foot, and can serve them. Before, they were invisible on the client.
- **Crash safety:** an error in the mod's per-frame work, map loading or quit handling is now logged once and the game keeps running, instead of the error reaching the engine. Writing a log line can no longer fail in a way that escapes.
- **Joining while others play:** the host now handles each network event fully before the next, so a joining player can no longer get a shelf or stock change before its own copy of the station's state.
- **Ghost players:** a position that arrived after its player left no longer leaves a frozen copy of that player behind.
- **Bad positions:** player and customer positions that are not finite or lie far outside the world are dropped on arrival instead of being shown and relayed.
- **Shelf and warehouse updates that failed silently:** when the game refuses a stock change from the host, it is now logged once per product, and the warehouse keeps retrying it as shelves already did instead of dropping it. A message with a name or list too long to send is logged once per type instead of arriving cut short without a word.
- **Remote checkout:** a client could not start the checkout of a host customer that had waited at its register for more than a few seconds, because the game empties the register's queue. The client now keeps the customer at the head of the queue until its result goes to the host.
- **Doubled customers after joining:** a client that loaded the host's world kept its own customers from the save, under the host's, and they queued at its register with the host's. It now removes them as they appear.
- **Queue notifications:** the host's "Customer at [CASH REGISTER] xN" line now drops when a client serves one of its customers, and both players see the same counts.
- **Main menu buttons:** Enter and gamepad A now work on Host co-op and Join co-op, not only the mouse. The buttons sit under Load instead of below the social links.
- **Overlay:** the co-op text hides with the game's HUD (F1) and in photo mode, so it stays out of photos.
- CoopProbe `uispike.lua` finds the live main menu instead of the menu blueprint's empty template.
- CoopProbe no longer logs a failed hook with a stack trace on the first map load. The game instance blueprint has no network or travel error event to hook, so only the engine's are hooked.

### Added
- **New co-op HUD:** a status bar in the game's orange with the mode, player count and transport, and the room code in large letters while hosting by code. Joining shows a progress strip, filled while the world downloads. Messages are colour-coded by kind (join, leave, warning, error), slide in, show their remaining time and close up as they leave. The Left Alt player list has a colour per player, host and you labels, and ping bars. Name tags shrink and fade with distance, show the distance past 10 m and a lag warning at 150 ms or more, and players out of view get a marker at the screen edge. Below 1080p the HUD scales down instead of keeping its 1080p size. The icons ship in `Mods/GSSCoop/ui/`.
- **Host and join by room code:** Host co-op and Join co-op in the main menu now ask how. Hosting with a room code shows a 6-character code on screen (and copies it); anyone who types it under Join with a room code finds the game through Steam and joins, without being a Steam friend or knowing an address. Steam invites work as before. The Co-op tab has the same buttons.
- **Steam overlay on the game window:** the README now says to set `GuiConsoleVisible = 0` in `UE4SS-settings.ini`. With the UE4SS window open from the start, the Steam overlay and invite dialog opened on it instead of the game.
- **Room code (protocol 23):** a host can set `[Network] RoomCode` (or Room code in the Co-op tab), and then only players who send the same code can join or download its save. Steam invites carry the code, so only players joining by address type it. The host also drops a connection that sends no Hello within 5 s and a save download that stops for 20 s, and a full ENet host now tells an extra player it is full instead of not answering.
- **Fueling host customers:** a client showing the host's customers can pick up the nozzle and fuel the host customer at a pump. The host pays and the customer leaves on both screens. The price of the fill still comes from the client's game. Protocol 21: `CustomerSpawn` carries the job each car was set up for, so a client's copy of a pump customer's car has its fuel cap. Protocol 22: `CustomerTask` carries the fuel the customer wants.
- **Join loads the host's world (protocol 20):** a joining client first downloads the host's save, writes it over its own (backed up), loads it through the main menu's Continue and then joins, so the building, upgrades, trash and progress match the host's (`[Features] LoadHostWorld`, default on). The host sends its newest autosave since loading, otherwise the save it loaded.
- **No save, no join:** joining without a save of your own now says so instead of waiting on a Continue button that never enables.
- **Steam co-op:** play over Steam networking with no port forwarding.
  - The host opens a friends-only lobby; friends join through the invite overlay, "Join game" in the friends list, or a Steam launch from an invite.
  - A host listens on Steam and ENet at once (`[Network] Transport=Auto`); `Steam` or `ENet` limits it to one. `JoinAddress` also takes `steam:<id64>`.
  - Uses the game's own `steam_api64.dll`; no Steamworks SDK files are shipped (ADR 0003).
- **Handshake (protocol 19):** the host turns away a different game build or mod version with a clear reason. Different DLCs only warn both players.
- **On-screen co-op UI:** a status line, messages for joins, leaves and errors, name tags above other players, and a player list with ping while Left Alt is held (`[Features] ShowOverlay`, `NameTags`).
- **Co-op tab** in the UE4SS window: name, transport, join address, host, join, leave, invite friends, players with ping, kick, versions and a button that opens the log folder.
- **Main menu buttons:** Host co-op loads the latest save, hosts and opens the invite dialog. Join co-op finds a Steam friend who is hosting (no invite needed), loads the latest save and joins; an invite accepted at the main menu does the same.
- **No pause in co-op** (`[Features] NoPauseInSession`, default on): the ESC menu keeps the shared world running during a session.
- **Kick:** the host can remove a player, who sees "kicked by host".
- Client save protection (`[Features] ProtectClientSaves`, default on): joining backs up your world saves, which are put back when you leave and before the next map loads. Saves written in between go to `Saved/GSSCoop/set-aside/`. A crash mid-session is recovered on the next start.
- CoopProbe Lua research mod with these keys:
  - Ctrl+F2: pawn log
  - Ctrl+F3: test actor spawn
  - Ctrl+F11: arm hosting on the next save load
  - Shift+F11: join
- Scripts:
  - `deploy.ps1`
  - `launch-two.ps1` (host/client roles)
  - `net-override.ps1` (EOS P2P off)
  - `check-size.ps1`
  - `collect-logs.ps1`: zips UE4SS, GSSCoop, CoopProbe and game logs plus the newest crash report to the Desktop. `deploy.ps1 -Mod GSSCoop` copies it into the mod folder so players without the repo can run it.
- CoopProbe `uispike.lua` (off by default): pause, main menu and HUD drawing probes for in-game UI.
- Docs: findings, protocol draft, conventions, architecture, ADR 0001 (custom sync layer).
- GSSCoop C++ mod (milestone 1, untested in game). RE-UE4SS is pinned to v4.0.0, and ENet is pinned to v1.3.18.
  - **Keys:** F6 hosts and F8 joins. Press the same key again to leave. The game itself uses F1, F5 (quick save), F7 (bug report) and F9 (quick load), whatever modifiers are held, and F10 opens the Windows menu.
  - **Keybinds** only react when the game's own window has focus.
  - **Handshake:** checks the protocol version, the map, and whether the session is full.
  - **Host:** relays transforms between clients.
  - **Network:** transforms are sent at 20 Hz.
  - **Puppets:** remote players appear as interpolated cubes.
  - **Config:** `Mods/GSSCoop/config/GSSCoop.ini`, with name, join address, port and feature flags.
- `scripts/dump-game.ps1` and the CoopProbe F11 key / auto-dump-on-load run every UE4SS dumper and collect the results into `research/dumps/`.
- FModel is set up under `tools/` (git-ignored).
- GSSTracer research mod. It hooks Blueprint script calls, native `/Script/GSS2` functions and ProcessEvent natives.
  - **Keys:** F3 records a baseline that mutes idle noise, F2 starts and stops a recording, F4 clears the mutes.
  - **Filtering:**
    - Functions that run on 4 consecutive frames are muted, as are functions called more than 30 times a second.
    - Bursts of calls within a single frame are kept.
    - Include/exclude filters are set in `GSSTracer.ini`.
    - `[Baseline] Keep` lists functions F3 never mutes (customer spawn and task start, hour-tick handlers by default).
  - **Output:** an indented trace with a summary.
  - **Arguments:** functions listed in `[Params] Functions` are logged with their input values, for example `UpdateHappyAngry(Count=-1, ...)`. Calls whose frame can't be read show `(?)`.
- GSSCoop hook layer (`HookRegistry`): pre/post hooks on native and Blueprint UFunctions declared in one line by path, with parameters read by name and size-checked. Missing functions are retried and logged once. `[Features] HookProbe=1` logs wallet changes and customer payouts through it.
- Customer montages and car seats, protocols 13-16: replicas get in and out of cars with the host's montages and are attached to the replica car while the host's customer sits in its car.
- Customer replicas, protocol 12: a client with `SuppressClientLogic=1` also shows the host's customers on foot, walking and idling with their speed, hidden while inside a car, and playing the host's paying, angry and talking animations (`CustomerAnim`).
- Car colours, protocol 11: replica cars get the host car's random paint (every override on its paint material). A client showing replicas also removes the customers its own save loaded, which sat under the replicas and made them flicker.
- Customer car replicas, protocol 10: the host streams `AiTransforms` (customer and car positions) at 20 Hz. A client with `SuppressClientLogic=1` spawns the host's cars without AI or physics and moves them with the host's. Customers on foot are not shown yet.
- Customer announcements, protocol 9: the host sends `CustomerSpawn` (customer and car classes, ids and transforms) for every customer it spawns and every one already on the map, and `CustomerGone` when a customer or car disappears. Clients keep the list; showing those customers on clients comes next. `[Features] ShareCustomers` (default on).
- Request/result messages, protocol 8: `ActionRequest`, `ActionResult` and `ActionApplied`, a generic way for a client to ask the host to decide an action. No game actions use it yet.
- Shared warehouse, protocol 7: deliveries unloaded on any machine and restocking from the warehouse change everyone's warehouse stock (`WarehouseDelta` to the host, `WarehouseStock` back, `WarehouseContents` on join). Orders themselves stay local (the host's game can't place one without its PC screen). `[Features] ShareWarehouse` (default on).
- Station locks, protocol 6: one player at a time per register and per fuel pump. Using one claims it on the host (`LockClaim` / `LockRelease` / `LockState`), and other players can't start it until it is free. `[Features] LockStations` (default on).
- Shared shelf contents, protocol 5: restocking, hand placement and sales on any machine change the same shelves everywhere (`ShelfDelta` to the host, `ShelfStock` back, `ShelfContents` on join). The warehouse is still per player. `[Features] ShareShelves` (default on).
- Time of day sync, protocol 4: the host sends its game clock and sky time every game minute (`TimeSync`), and clients snap to it when 2 or more minutes off. With `SuppressClientLogic` on, hour-tick events (shift check, new employee offers, thief event) only run on the host. `[Features] SyncTime` (default on).
- Shared money, protocol 3: one wallet per session, owned by the host. Clients send their wallet changes (`MoneyDelta`), and the host applies them and broadcasts the balance (`MoneyState`), so either player's sales and purchases show on both screens. `[Features] ShareMoney` (default on).
- Network entity registry, protocol 2: the host gives shared world actors a `netId` (`EntityBind`, `EntityGone`), and clients map each id to their own actor by level path or by class and position. Shelves, pumps, registers and bins are shared at session start.
- Client suppression (ADR 0002): `HookRegistry::block()` skips Blueprint functions and natives called through ProcessEvent. It can stop a joined client from spawning its own customers (`[Features] SuppressClientLogic`: 1 = as a client, 2 = always). Off by default until customers replicate from the host, otherwise the client's station stays empty.
- System map (`docs/systems/`) built from GSSTracer traces recorded on a level 2 save:
  - New: `shop.md` (shelf stocking, register checkout), `orders.md` (PC product orders, delivery truck, unloading), `money.md`, `time.md`.
  - Updated: `fuel.md` (price change, full fill-up with payment), `interaction.md` (trash into bins, trash bag), `customers.md` (visit ending in a cancelled checkout).
  - Key findings: the wallet is per player (`GSSPlayerState:AddMoney`), so co-op needs a host-owned shared wallet. All customer income flows through `AIHumanBase_BP_C:Task Result`. Midnight is not an event: the day number just increments.

- Remote checkout (protocol 18, `ServeHostCustomers`): a client can check out the host's customers at its register. The client runs the game's own checkout on the customer's replica, and the host pays and finishes the real customer.
  - The replica stays in the register queue until the checkout ends, even if the host customer moves on; leaving mid-checkout made every scan fail. If the register's queue loses the customer during the checkout anyway, the client puts it back. The basket is no longer counted twice.
- HUD queue lines on a client: "Customer at [CASH REGISTER] xN" and "[FUEL] xN" count the host's waiting customers instead of showing x1.
- Customer tasks (protocol 17): clients now know what each host customer is doing (shopping, queueing, fueling, leaving), which station it is at, in what order customers reached it, and whether a player is serving it.
- Clean session ends. Closing the game says goodbye to the other players, and the ENet thread is joined before the game exits. A crashed game or dropped connection is noticed after 5 to 10 s instead of 30, and the log says whether a player left or stopped responding.
- Remote players are customer characters instead of cubes, with a walk animation that follows their speed. A sprinting player runs, and jumping doesn't play the walk cycle. The cube is kept as a fallback.
- Faster join failure. A client gives up after 5 s when the host doesn't answer and logs the address with likely causes. A host that answers but never accepts the join is dropped after 10 s, and a refused join ends the session at once.

### Changed
- The GSSCoop source is grouped into subfolders by system (`game/customers/replicas/`, `core/sync/`, `platform/steam/` and so on), and the synced systems moved out of `CoopController` into `SyncSystems`. No behaviour change. `docs/CONVENTIONS.md` says when to add a subfolder.
- Files over the size warning were split, with no behaviour or wire change: the protocol codec (per-message `write`/`read`), `Session` (handshake, state events), the ENet thread, the customer replicas and actor helpers, the remote checkout (`game/shop/checkout/`: host, client, one staged customer) and the CoopProbe listen-server spike (`listen.lua`).
- `scripts/launch-two.ps1` lays the instances out in columns on the primary screen, each game with its UE4SS Debugging Tools window below it (always on top). The UE4SS text consoles are minimized and other screens are left alone. A hidden watcher (`-Watch`) puts the windows back when loading a save applies the game's own resolution setting, and exits when the games close. `-LayoutOnly` re-applies the layout once. Window helpers are in `scripts/lib/WindowLayout.ps1`.
- `scripts/build.ps1` only runs the CMake configure step for a new build dir or with `-Reconfigure`. A no-change build dropped from ~45 s to ~3 s.
- Shared code moved to `mod/common` (the GSSCommon static lib: clock, focus, INI helpers).
- Unit tests moved to `mod/tests` and now cover the tracer's filter too (49 tests).
- `scripts/build.ps1` builds the mod and runs the off-game unit tests (43 tests: core and ENet loopback).
- `scripts/deploy.ps1` installs C++ mods to `dlls/main.dll` and adds them to `mods.txt`.
