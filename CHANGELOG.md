# Changelog

All notable changes to this project are documented here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the mod version follows [SemVer](https://semver.org/) (`0.y.z` while in development).

## [Unreleased]

### Changed

- **Faster reactions between players.** Many things now reach the other players sooner: door, lever and switch clicks, a quest step finishing and what it unlocks, a customer becoming ready to serve at a pump or register, delivery truck doors and cargo, dropped litter, put-down shelves and decorations, queue points and roof or floor changes, station claims, the tanker hose, register wear, collectible cards, Dennis and Elvis, and popularity. Anything a player does that the game reports to the mod is sent in the same frame instead of the next one.
- **Other players move closer to real time.** Their characters are shown 75 ms behind instead of 100 ms, and a destroyed customer or car disappears on clients at once instead of standing frozen for up to half a second.
- **Less work every frame.** Customer and car copies on a client are moved only when they moved, the shelf, warehouse, wall, litter, trunk, mail, chart and unlock checks stop early when nothing changed, a held tool is read at its send rate, the HUD draw reuses its calls, and the mod's calls into the game no longer allocate each time. A player standing still sends one position a second instead of twenty.
- **Smaller, more useful logs.** The log is written to disk at most twice a second (at once for warnings and errors), the list of hooked functions at start is a summary line unless verbose logging is on, and a repeated quest notice is logged once. The slow frame line names the three parts that took longest and the slowest message, and every message type has a name in the net lines.

### Fixed

- **Stretched pump hoses.** A pump's hose no longer stays stuck in the air, stretched out to where another player held the nozzle. It hangs down again once the nozzle is back on the pump, for the host and for clients.

## [0.7.0-beta] - 2026-12-14

A client can ride along on Rudy, order the station painters and the garbage truck from the PC, buy sticker designs and collectible cards through the host, and earns achievements for purchases. Broom pushes are shared, the desync check now compares loaded sublevels, the version shows on the main menu, and crash reports carry what is needed to read them. Protocol 48, so every player needs 0.7.0-beta; players on 0.6.0-beta get it from the Update button.

### Added

- **Achievements for purchases.** A client who buys a tech tree upgrade, a decoration or a camper through the host, or orders the garbage truck, now gets that achievement on their own PC, as in single player.
- **Sublevels in the desync check.** The desync check now compares the whole set of loaded sublevels. A client whose sublevels differ from the host's logs which ones and loads or unloads them to match (quest zones, cutscene levels, DLC levels and PC screen previews are left out).
- **Sticker designs.** A design bought in the airbrush picker is unlocked for every player and kept in the host's world. Before, a client's purchase was lost at the next session while the money stayed spent.
- **Riding along.** Press interact on Rudy while another player drives it to stand on its tracks (two spots, one each side); press it again to get off. The host decides who gets a spot.
- **Station painting.** A client's painting order on the PC (Services tab) is now made by the host: charged once, and the host's painters come for everyone. Before, the money was taken and no painters came.
- **Dev tools.** `scripts/find-class.ps1` prints a class from the newest header dump, or finds functions and their parameters in the object dump. `scripts/trace-diff.ps1` compares two GSSTracer traces. GSSTracer re-reads its INI at each trace start, names traces `trace-<role>-<time>.log` with a header naming the build, role, start time and filters, and `[Debug] DumpScript` writes a Blueprint function's bytecode listing. `docs/UE4SS-UPGRADE.md` gives the steps for moving to a new UE4SS release.
- **Host tools for every new feature.** Rows that open the PC painting, garbage and loan cards, open the sewer, raise the car wash to its automatic level and switch it on, unlock Rudy with a full tank, spawn a dune, give the airbrush, hire a worker on the current shift, leave workers owed wages, and teleport to the car wash pump room. `docs/HOST-TOOLS.md` lists every row.
- **Garage customer on a lift.** A Host tools row that spawns a repair customer and parks its car on a free lift through the game's own arrival, ready to raise and repair.
- **Pre-commit size check.** `scripts/install-hooks.ps1` turns on an optional git hook that blocks a commit when a staged file fails `check-size.ps1`. `check-size.ps1` also takes file paths and runs faster.
- **Card shop.** A client's collectible card purchase on the PC goes through the host: paid once from the shared wallet, kept in the player's record and back after a rejoin. Card purchases no longer clash with a host delivery truck on the road.
- **Broom pushes.** Trash a broom pushes slides to the same spot for every player.
- **Version on screen.** The GSSCoop version shows in the bottom left corner of the main menu (above the game's own version) and the pause menu, with "update available" when a newer release is out. The player list (Left Alt) shows it in its footer.
- **Untested game build warning.** The log and the Co-op tab say when the game build isn't the one this GSSCoop was tested on, and the host logs when it turns a player away for a different game build.
- **Game update scripts.** `check-exe.ps1`, `check-log.ps1`, `diff-dumps.ps1` and `compare-probe.ps1`; the smoke test fails on layout, hook, car wash and Steam problems in the logs, and `check-repo.ps1` compares the README's game build with the code and the installed game.
- **Crash reports.** `collect-logs.ps1` now also takes the newest UE4SS crash dump and `mods.txt`, and writes `build.txt` naming the installed GSSCoop and UE4SS builds. It replaces your Windows account folder with `%USERPROFILE%` in text files and drops the machine and account IDs from the crash context. `docs/CRASHES.md` explains how crash reports are read.

### Changed

- **Deploy.** `deploy.ps1` refuses while the game runs, and the dev scripts take the game folder from `GSS_GAME_DIR` (or `-GameDir`).
- **Release symbols.** `package.ps1` also writes `GSSCoop-<version>-symbols.zip` with the matching DLL and PDB, for reading crash dumps; the player zip is unchanged. The DLL no longer contains the folder it was built in.
- **Car wash hook.** The car wash brush hook finds the game's code by a byte pattern instead of a fixed address, so it survives game updates that only move code. If the pattern doesn't match exactly once, the hook stays off with one log line.
- **Layout checks.** Customers, puppets, buildings, doors and levers, events, vehicle wheels, the fuel tank, trash bins, held items, the card shop, bank loans and fuel orders check the game fields they use when a session starts (the menus, Host tools and the rest check theirs on first use), so a game update that changes one turns that part off with a log line instead of misbehaving.
- **Join timers.** The joining client's give-up timers (no answer, stalled download, host silent during its intro, intro too long) are now tested over a lagged link.

### Fixed

- **Garbage truck on a client's PC.** A client's PC garbage tab now shows the host's garbage truck as on its way while it is queued or emptying the container, and a second order is refused with the game's own message.
- **Painters on a client's PC.** A client's PC Services tab now shows the host's painters as on their way while they are queued or painting, and a second order is refused with the game's own message.
- **Layout warning on the HUD.** The HUD's red dot tags are read as a gameplay tag container, so the `CurrentRedDotTags is 32 bytes, expected 16` warning is gone and the leftover mail red dot check works again.
- **Status bar overlap.** The host's status bar no longer draws "Hosting" over the player count in small windows: HUD text is measured again after the map loads and whenever the window size changes.
- **Tags behind the game's HUD.** Name tags, edge tags and marker boxes stay clear of the game's own HUD (money and level, clock, task list, side notifications, key hints) instead of being hidden behind it.
- **Slow host saves.** A host that took a long time to save before sending its world could drop the joiner; the host's stall clock now starts when the save is sent.
- **Long intros.** The 240 s limit on a host's new-game intro no longer cuts off a download that is already under way.

## [0.6.0-beta] - 2026-12-14

Players can now talk and point things out: text chat, markers on what you look at, and a colour and character of your own that everyone sees. The mod can update itself from the main menu, the warehouse thief and the collectible cards are shared, and a refused join says which side is out of date. Protocol 47, so every player needs 0.6.0-beta; from here on the Update button takes care of that.

### Added

- **Update from the game.** When a newer GSSCoop is on GitHub, the main menu and the Co-op tab offer an Update button. It downloads the release, checks it, swaps in only the mod's own files and keeps the old ones as a backup; restart the game to finish. `[Game] AutoUpdate=off` turns the check off.
- **Clearer version refusals.** A refused join now says which side has the older GSSCoop, and the host gets a message when it turns someone away.
- **Text chat.** Press Y, type a line and press Enter; every player sees it bottom left in your colour, along with who joined and left. Lines fade after a few seconds and come back while you type. The key can be changed on the Co-op keys screen, and `[Screen] ShowChat` turns it off.
- **The warehouse thief on every screen.** When Dennis robs the host's warehouse, clients get the same note listing what he took, with his laugh, once they are free to read it. Their own game never takes stock a second time. Hosts can send him from Host tools, Customers & events. Protocol 47, so every player needs this build.
- **Collectible cards.** The five cards hidden around the map are shared: once anyone picks one up it is gone for everyone, in later sessions too, and it goes into the collection of the player who found it. When two players grab the same card, the first one gets it.
- **Markers.** Press middle mouse to mark what you look at. Every player sees a pin in your colour for 8 seconds, with your name, the distance and what it is: a shelf and its goods, a pump, a car, a customer, trash and more. Off screen it shows at the screen edge. The key can be changed on the Co-op keys screen (`Mark`).
- **Pick your colour and character.** A new Co-op look screen on the main menu (and the Co-op tab) lets each player choose one of 8 colours and one of 4 characters. Others see your colour on your name tag, in the player list, on your markers and on your character's top. Players on Auto always get a colour nobody else has.

## [0.5.0-beta] - 2026-12-13

The first beta. Co-op worlds keep their own saves and have their own screen, a returning player gets back where they were with what they held, and the tutorial, intro and story moments work together. Other players now visibly do things, and stickers, register looks, roofs, floors, loans, Elvis and the loan biker are shared, along with the PC charts. The co-op keys can be changed in game. Protocol 46, so every player needs 0.5.0-beta.

### Added
- **Everyone's sales in the PC charts:** a client's register sales, fills and product orders now show up in the host's PC economy charts, which every player sees. Protocol 46 (`EconomyAdd`).
- **Change the co-op keys:** the host, join, player list and state dump keys are read from `[Keys]` in `GSSCoop.ini` and can be changed on the new **Co-op keys** screen in the main menu or in the Co-op tab, with a warning for keys the game or another co-op key already uses. Shift+F6 no longer also counts as F6.
- **Airbrush stickers for everyone:** a sticker sprayed with the airbrush shows on every screen, removing one removes it everywhere, and players who join later see them. Protocol 46 (`PlayerDecalSpawn`, `PlayerDecalGone`, `PlayerDecalAnnounce`, `PlayerDecalsSynced`, action 200).
- **See what other players do:** picking up, putting things on shelves (high, middle or low), throwing, emptying bins, bagging litter, using doors and switches, scanning at the register and fuelling now play an animation on that player's body for everyone else. Protocol 46 (`PlayerGesture`).
- **Co-op worlds:** **Host co-op** now opens a list of co-op worlds in the main menu, each with its map, day, money and last players. Make a new one from a new game or from a copy of a single-player save, host it, rename it or delete it. A world keeps its own saves and player records in its own folder, and the single-player saves are never touched while it's loaded.
- **Hammer roofs, floors and queues for everyone:** a roof, shop or toilet floor, or register queue changed with the hammer changes on every machine, whoever did it, and players who join later get the current ones. Protocol 44 (`RoofLevel`, `FloorMaterial`, `QueuePoints`, actions 193 to 195).
- **Come back where you left off:** a client that drops, crashes or joins a later session of the same save gets back its spot, its tools (the one it held back in its hand), its trunk cards, its jerry can's fuel and the products it was holding. The host keeps each player's record beside every save. Protocol 45 (`PlayerRestore`, `playerKey` in `Hello`); the held tool and jerry can fuel in protocol 46 (action 197).
- **Elvis for everyone:** the ghost who walks the station at night comes from the host's game and walks the same route on every screen, and a client's game no longer sends its own. Protocol 45 (`ElvisSpawn`, `ElvisGone`).
- **The loan biker for everyone:** when a bank loan runs out, every player sees the biker's visit and its note, while the money, debt and popularity change only once, on the host. Protocol 45 (`LoanBiker`).
- **Pump tips on every screen:** the tip popup from a pump fill shows for every player, whoever earned it. Protocol 45 (`FuelTip`).
- **Register looks for everyone:** a register's counter model and colour changed with the hammer change on every machine, whoever did it, and players who join later see them too. Protocol 45 (`RegisterStyle`, action 196).
- **A client's pump tips count:** tips a client earns at the pump now count toward the host's tip stats and challenges.
- **Rudy looks alive for everyone:** players watching someone drive Rudy see its wheels spin and steer, its lights, exhaust and engine sound, the boost, the exhaust pipes' heat glow and the engine crash. Protocol 45 (`VehiclePose`).
- **Players block each other:** you bump into another player's body as it moves, arms and legs included, instead of walking through them. Cars, items and customers on your screen still pass through them.
- **Bank loans:** a client can take a loan on the PC's bank tab; the host's game takes it, so the money and debt count once, and the loan's deadline shows for everyone, players who join later too. Protocol 43 (action 181).
- **Garage repairs in everyone's stats:** a repaired car counts in the player stats of every player who fixed one of its parts, the host only if it fixed one too.
- **PC economy charts on clients:** the PC's daily economy app shows the host's numbers on every machine, and players who join later get the full history. Protocol 43 (`EconomyDay`, `EconomyDayKeys`).
- **Tools for sale follow the host:** tools that a quest opens for sale in the PC Tools tab open for clients too. Protocol 43 (field mirror row 6).
- **Dennis's stink bomb hits clients:** he throws it at whichever player comes close, not only the host's.
- **A client's failed lockpick:** the host sets off the car's alarm, empties the trunk and sends the customer home, so everyone sees the same result. Protocol 43 (action 82).
- **Host: new game:** the Host co-op list starts a new game and hosts it from the intro. Friends who join while the host's intro plays start a new game themselves and watch the same intro, then load the host's world. Protocol 39 (`WorldWait`).
- **Station power:** the generator is the host's. A client's click is made by the host, and every machine powers on through the game's own power event (toggle row 8).
- **Garbage truck orders:** a client's order on the PC is made by the host, which queues its truck and tells its quests (action 190).
- **Prologue loan:** the host's credits and loan deadline show for everyone, and a client paying the loan on the PC is paid by the host once. Only the host can take a new loan (`LoanState`, action 180).
- **Story moments:** phone calls play for every player, the booth rings for everyone, the quest 32 biker scene plays for every player, and the VIP's quest marker shows on clients (`StoryCue`, `StoryState`).
- **Tools bought for everyone:** a tool bought in the PC Tools tab, like the tutorial's trash bag or paint roller, now goes to every player with the game's new item popup; only the buyer pays, and late joiners get it too (`KeyItemBought`, `KeyItemsBought`).
- **Key items for everyone:** when one player picks up the tutorial's jerry can, lockpick or warehouse key, every player gets one and the pickup disappears everywhere (`KeyPickupTaken`, `KeyPickups`).
- **Rudy's fuel is shared:** the host owns it, a client's driving and pours count on the host, and everyone sees the same level (`VehicleFuel`, `VehicleFuelDelta`).
- **The car wash pistol in other players' hands:** everyone sees the pistol move with the player holding it, its nozzle, and its water spray and sounds while they fire; it goes back to its station when they put it down. Both players need the new build. Protocol 43 (`WashPistol`).
- **Fuel delivery marker on clients:** while the host's tanker waits at the station tank, clients see the game's marker on the tank's valve too, and it goes away when the pour ends. With the automatic valve owned, clients get neither the marker nor the "Fuel delivery" line, as on the host.
- **The tutorial trunk (quest 24):** a client can open it; the host opens its copy so the quest counts, and the loot goes to the client.
- **Story events on clients:** the station power event, the loan deadline and the first employee offers that quests start now exist on clients too.

### Changed
- **Easier-to-read co-op menus:** the Host co-op, Join co-op, room code and Co-op keys screens sit on a dark see-through panel, with shadowed text, smaller grey help lines, status notes on their own line and the game's capitals on every button. The Join pages now replace the game's buttons like the other co-op screens.
- **Lighter on the game and the network:** money and clock checks run 10 and 4 times a second instead of every frame, shelves are read a few per frame instead of all at once, and a few scans only look at the objects they need. A tool moving in someone's hand now sends only its pose, and a customer sitting in a car isn't sent separately from the car. A `[perf] net` log line every 30 s shows the traffic. Protocol 46 (`ToolPose`).
- **Other players' tools appear without a hitch:** their held tools reuse hidden copies and load in the background, so taking a tool out no longer stalls the frame.
- **Less network traffic:** customer, car and item positions take about half the bytes, and held tools, carried pallets, register dirt, car wash pressure and worker energy no longer wait behind other messages while they change. Both players need the new build. Protocol 42.
- **Smoother on a bad connection:** customers, cars and other players keep moving through short dropouts and ease back into place instead of freezing and jumping.
- **Lighter on the frame rate:** the placement, shelf, warehouse and station checks do less work each pass, and the car wash measures dirt only after someone sprayed.
- **Joining no longer needs a save of your own:** the host's save is loaded directly, like F9; the menu's Continue is the fallback.
- **Purchases made for a client count for quests:** sectors and outdoor decorations a client buys now fire the host's quest and challenge events, and the decorations-bought stat goes to the buyer.

### Fixed
- **Vacuumed bins filled up again:** a bin a client emptied with the vacuum gun now empties for everyone instead of going back to the host's fill level.
- **Old save backups pile up:** only the newest 10 folders of saves set aside after co-op are kept.
- **New workers took 15 s to show on clients:** a worker hired during the session now appears for clients right away; before, every new hire was taken for one already in the client's save and waited for it.
- **Only the broom moved when another player swept:** their character now plays the sweep made for its own body, so the whole body sweeps.
- **Shelf, warehouse and money counts flickering on a client:** a client now waits for the host's answer to its own change instead of taking any host value for it. Protocol 45 (change numbers in `MoneyState`, `ShelfStock`, `WarehouseStock` and their deltas).
- **A fired worker reappearing on clients:** a destroyed worker, key pickup or other actor is no longer found again by the next scan before the game cleans it up, so it isn't announced over and over.
- **Sync stuck after an interrupted game call:** if a game call the mod watches didn't finish normally, host calls could stop reaching clients and garage stats kept going to the last job's players. That now clears itself on the next frame.
- **Customer cars sliding across the lot on clients:** a car the host's game teleports, such as one that got stuck and was put back on the road, now appears at its new spot at once instead of gliding there. Protocol 45 (`AiSnap`).
- **Leaving a client's lockpick with Escape:** the trunk's items are now emptied for everyone, as in single player, instead of only on that client. Protocol 44 (action 82).
- **A repaired car stuck on a raised lift after loading:** a lift that was up when the game was saved now ends its job on the last fix after a load or rejoin, instead of waiting for a button press.
- **The loan biker charged a client's wallet:** a client's own copy of the loan biker no longer takes money from the shared wallet.
- **Car lift screens on clients:** they now drop with each fix, and the garage HUD's repair counter closes when the host's job ends.
- **The quest 32 biker scene played wherever each player stood:** it now plays for every player next to where it started, and closing a phone call closes it on every screen. Protocol 43 (`StoryCue`).
- **A finished car wash car stayed dirty on clients:** when the wash reached its target and the game cleaned the rest, only the host's car came out fully clean.
- **Counts jumping back on a client:** taking several products or spending twice in quick succession no longer shows the older shelf, warehouse or money value for a moment.
- **Out of sync on shelves after a shelf was stored:** a player who joined later could keep reporting a shelf mismatch that resyncs could not fix.
- **Big warehouses cut short:** a warehouse with more than 255 kinds of item now reaches clients whole.
- **One failing part no longer takes the rest down:** an error in one synced system or message is logged and contained; a system that keeps failing is switched off for the session with a notice.
- **Clients ran ahead in the tutorial:** many tutorial steps finish from their own Blueprint code, which got past the client's block, so a client finished steps alone and the host stalled. Every such finish is now blocked or reported to the host.
- **Paid twice when a client caught up:** quest steps that pay or refill shelves in their own code (quests 29 and 32) no longer send that money or stock to the host again.
- **Counted twice:** emptying bins, sweeping footprints, Dennis, setting up shelves and collecting the loan are counted by the host only.
- **Quest cutscenes cut short on clients:** the generator and open-sign sequences now play to the end before a client catches up.
- **Duplicate graffiti in the Dennis quest:** a client no longer sprays its own set next to the host's.
- **Pouring a jerry can into Rudy didn't fuel it:** the other player's game wrote its own empty tank back with Rudy's pose, so a pour was lost on both machines. Vehicle poses no longer carry fuel that is applied.
- **Trash bags hanging in mid-air:** items in someone's hands or in flight were named as new litter where they were at that moment, and the other machine made a copy there with no physics. Item sync now owns those until they lie still, and new litter is named only once it has stopped moving.
- **Thrown items land where the thrower's did:** a copy of another player's dropped or thrown item now settles on their rest pose instead of the last streamed one, and one whose owner has sent no pose for 5 s falls to the ground.
- **Dennis kept coming back on clients:** after he left, the host's game still listed him until it cleaned up, so clients got a new Dennis every second, each with a laugh. Each Dennis now has one id for his life, and a client hears his laugh and lines once, when the host's Dennis makes them.
- **Heavy stutters in co-op:** looking up a game object that isn't loaded no longer scans every object in the game, which hooks still waiting for their Blueprint did every 2 s. The host's customers and cars now load their classes in the background and appear one per frame, instead of stalling a client for up to 200 ms each. Every 30 s the log reports the frame rate, the time spent in the mod's hooks and any slow asset load.
- **Shelves and decorations turned the wrong way:** a piece placed by another player now faces the same way for everyone instead of its default facing (a painting no longer sticks sideways into the wall), and a moved piece is no longer sent back and forth twice a second.
- **Dunes cleared by digging stayed on the other machines:** the last dig of a dune removes it inside the game's call, so it was never sent. Now it is, from the host and from clients.
- **Getting out of Rudy showed a second or two late:** the others now see the driver get out as soon as they do (`VehiclePose` seated bit).
- **Rudy's bucket was choppy for other players:** the arm streams smoothly while it fills, and the others see the pour-out animation and the sand shrink when it empties (`VehiclePose` pouring bit).
- **More stutters fixed:** the host's customers and cars now really load in the background (the first try called a function that doesn't exist), other players' held tools load in the background and are reused, and class lookups, name tag text sizes and a closed Host tools tab no longer cause periodic hitches. The perf log names the hook behind a slow frame.
- **Stutter while another player walks towards or away from you:** name tags shrank smoothly with distance, and every new text size made the game draw the font again, stalling a frame for 30 to 40 ms. Tags now have two sizes, full and small past about 20 m. A HUD text call that takes 5 ms or more is logged with its text and size.
- **A host in a new game could send an old, unrelated save** when its world hadn't saved yet.

## [0.4.0-alpha] - 2026-12-11

Walls, windows, doors and pillars swapped with the hammer and Dennis the graffiti artist are now shared, graffiti shows at the host's size, and syncing is smoother: steadier movement, polls spread over frames and better LAN connections. Protocol 38, so every player needs 0.4.0-alpha.

### Added
- **Walls changed with the hammer:** swapping a wall, window, door or pillar with the hammer now does it for everyone, a client's swap included, and a joiner gets the changed walls. Host tools has an "Unlock hammer (wall editing)" row for the host. Protocol 38 (`WallSwap`, action 133).
- **Dennis on clients:** the graffiti artist now shows on clients, walking to the same walls, spraying with his smoke and sounds, and going home. A client can hit him and the host's Dennis reacts. Host tools has a "Send Dennis" row. Protocol 38 (`DennisSpawn`, `DennisGone`, `DennisSound`, action 162).
- **Frame time in the state dump:** the state dump (Shift+F6) now lists how long the mod takes per frame and which sync systems take the most. When frames spend 4 ms or more in the mod, the log says so with the system that took longest, at most once every 30 s.

### Changed
- **Steadier movement of other players and customers:** positions that are sent 20 times a second were really sent about 15 times a second at 60 fps, unevenly. They now keep their rate.
- **Polls spread over frames:** checks with the same interval (most run every half second) all ran in the same frame for the whole session. Each now runs in a frame of its own.
- **LAN and direct IP connections:** ENet no longer drops position updates or slows reliable messages when the ping jitters, and a large position update can no longer hold up everything behind it.
- **Trash and dirt check:** the once-a-second check reads only pieces it has not named yet, not every piece in the world.
- **Host order probe:** now only runs with `delivery` in `[Debug] ExtraLogging`. It caused a short stutter on the host at every products or fuel order.
- **Resync limit:** the host answers a resync request once per 15 s per player, not 30 s, which dropped every second request.

### Fixed
- **Slow fuel tankers for clients' orders:** when the game holds a client's tanker in its spawn queue, the host now waits up to 5 minutes for it before pouring the fuel straight into the tank, and the log says the tanker is still queued instead of "never spawned".
- **Graffiti size on clients:** graffiti and other scaled trash and dirt now show at the host's size on clients; the scale was never applied to the copies.
- **Fuel tank message flood:** while a client filled a car, its game and the host answered each other's fuel tank message at once, up to one reliable message per frame each way. The client now reports its use twice a second.
- **Car wash spray watcher:** an error in it could reach the game's own code, and it kept running without a session.
- **A sync system that fails to stop** no longer leaves the systems before it running after the session ends.

## [0.3.0-alpha] - 2026-12-10

Most of the station is now shared: deliveries and the fuel tank, trash, quests and timed challenges, workers, the car wash, garage repairs, the lottery, placing shelves and decorations, tools in hand, wall paint, mail and station stats. Clients reconnect after a drop, a desync check resends what drifted, and a Host tools tab helps with testing. Protocol 37, so every player needs 0.3.0-alpha.

### Added
- **Hidden decorations and extra features:** hiding or showing an owned decoration in the PC's decoration list now does it for everyone, a client's toggle included, and a joiner sees it as the host has it. Extra features (the automatic valve) are copied from the host. Protocol 37 (`DecorationsHidden`, action 72), `ShareBuilding`.
- **Your own stats for your serves:** a register checkout, fill or hand wash done by a client now counts in that client's own player stats and achievements instead of the host's. Protocol 37 (`StatCredit`).
- **Mail the host has:** a client now gets any mail the host's game has and its own lacks, with the host's date and the new mail notice, for example when their quest lines differ. Host tools has an "Add a mail" row to test it. Protocol 37 (`MailList`).
- **Game update checklist:** `docs/GAME-UPDATE.md` lists what to check and redo when Steam updates the game.
- **Customer car hoods for clients:** a client opening or closing the hood of a customer's parked car now does it on the host's car, so everyone sees it open and hears it. Protocol 37 (action 105).
- **Refused purchases:** when the host turns down something a client tried to buy (not enough money, already bought, not unlocked yet), the client now sees why in the game's own message box on its PC, or a mod message if the PC is closed, instead of nothing. Protocol 37.
- **A register in use, as others see it:** the player at a register stands behind it where a cashier would, and its conveyor belt runs with its start and stop sounds while they hold Shift. Protocol 37 (`belt` in `CheckoutEvent`), `ShowOtherPlayers`.
- **Timed challenges:** the host's game picks the timed challenges; every player sees the same one, its count and its time left, and it ends for everyone at once, with the popularity reward paid once. Clients no longer roll their own. Host tools rows start a challenge, complete it or run its timer out. Protocol 37 (`ChallengeState`).
- **Watching garage repairs:** while a player is in a repair minigame, the other players see its pieces move at the car (the new wheel going on and its screws, the mirror, the oil or coolant bottle, the battery, the spark plugs), the car's own piece hidden while it is off, "Repairing a wheel" and so on under the player's name tag, and the player turned to the part. The scratches on a door show while a player rubs them off, fading as they go. Protocol 37 (`RepairShape`, `RepairPoses`), `ShareCustomers` and `ShowOtherPlayers`.
- **Register totals shared:** the "Products Scanned" count and the average scan time at the bottom left of the register minigame are now the same for every player and count everyone's checkouts at that register. Before, each player saw their own, and a client's could show more products scanned than products. Protocol 36 (`RegisterTotals`, `RegisterCounted`), `ShareCustomers`.
- **Popularity from a client's own player, and the "+$" popup for everyone:** a client littering or hurting a customer now costs popularity in the host's game, so it counts for everyone instead of being put back. The "+$" popup a paying customer brings up shows on every player's screen, and a client's popularity bar plays the up or down animation that matches the change. A customer a client hits with a thrown item now reacts for every player, not only on the thrower's screen. Protocol 36 (`MoneyPopup`, actions 160 and 161), `CopyHostValues` and `ShareCustomers`.
- **Rudy the digger in co-op:** one driver at a time, decided by the host; a player pressing F on Rudy while someone else drives it gets nothing, and one who got in at the same moment is put back out. The driver's game drives Rudy and the others see it move, work its bucket, fill and empty it, and roll to a stop, with the driver's fuel and overheat. The dunes it digs shrink for everyone, and a joining player gets every dune's stage. The reset button is skipped while anyone drives Rudy. While a player drives, the others see Rudy's own driver at the controls, and the player's character again once they get out. Protocol 35 (`VehiclePose`, `DuneStage`), `ShareVehicles`.
- **Garage repairs in co-op:** a repair customer's broken parts are the host's, so every player sees the same job. Any player can raise the lift and fix tires, mirrors, scratches, oil, coolant, batteries and spark plugs; a client's repair is made in the host's game, which pays once, and the lift moves for everyone with the job's 3, 2, 1 countdown. Two players can't repair the same part at once. Protocol 34 (`GarageCar`, `GarageCarGone`, actions 102 to 104), `ShareCustomers`.
- **Host tools: garage:** an Unlocks row builds the workshop and sets its car lift and car parts tags, a Maintenance row fills every garage shelf with tires and parts, and another fixes the broken parts of the cars on the lifts. Both show the shelf stock and the cars on the lifts.
- **Host tools: buy another caravan:** an Unlocks row buys the next worker caravan, without the station level the game asks for.
- **Lottery machine:** the lottery round is the host's, and any player can run it from the machine's screen. A client's presses are made on the host's screen, so the stake and the payout happen once, and everyone sees the same screen, timer, earnings, winner and lights. Host tools rows unlock the machine's section and sell a ticket. Protocol 33 (`LotteryScreen`, action 150), `ShareCustomers`.
- **Customer faces and popularity on clients:** the happy or angry face over a host customer now shows on clients. A client's popularity can no longer drift from the host's: if the client's own game changes it, the host's value is put back within a second. Customers on a client no longer cost popularity a second time by stepping in trash or passing a full bin or an open manhole, and a client no longer pays popularity level-up rewards of its own. Protocol 33 (`CustomerMood`), `ShareCustomers`, `CopyHostValues`.
- **Customer reactions on clients:** when a host customer can't find a product, clients see the missing product over its head, and customers' speech bubbles and voice lines now show on clients too, not only the talking head. Protocol 33 (a forwarded call row), `ShareCustomers`, `RepeatHostEvents`.
- **Reconnect after a drop:** the host keeps a dropped client's player slot for 5 minutes. The client goes back to the menu, rejoins on its own every 15 s (Esc to stop) and is put back where it was. After a crash, joining the same host by hand within 5 minutes gets the old slot and player number back (`config/rejoin.txt`). Protocol 32 (`rejoinToken` in `Hello` and `Welcome`).
- **Customer cars:** a parked customer car's doors, fuel cap and hood can be used on clients, not only at a pump, and its lamps, alarm and hood match the host's. Protocol 32 (`VehicleState`), `ShareCustomers`.
- **Desync check:** every 10 s the host sends a summary of money, time, entities, shelves, the warehouse and the fuel tank. A client that stays out of step on a part logs which one and gets it from the host again, at most once every 30 s. Shift+F6 shows how many checks ran. Protocol 32 (`StateDigest`, `ResyncRequest`), always on.
- **Bad connection simulation (testing):** `NetLagMs`, `NetLossPercent` and `NetDuplicatePercent` under `[Debug]` add lag and lose or repeat what this machine sends, to test co-op on a poor connection without other tools. Reliable messages are only delayed. All 0 by default.
- **Mail read state:** mail read on the PC by any player is read for everyone, and the new mail notification clears. Protocol 31 (`MailRead`, `MailOpened`), `CopyHostValues`.
- **Wall paint:** painting a wall, plain, metallic or wallpaper, shows for everyone, and joiners get the current colours. Protocol 31 (`WallPaint`, `WallPainted`), `ShareBuilding`.
- **Placing shelves and decorations:** placing, moving and storing shelves and decorations shows for everyone; a client's placing is done by the host, and joiners get the layout. Protocol 31 (`PieceSpawn`, `PieceMove`, `PieceGone`, `PiecesSynced`, actions 130 to 132), `ShareBuilding`.
- **Tool use:** other players see a tool move when it's used, with a sweeping body animation for the broom. Long tools stand working end down. Protocol 31 (`ToolCarry` use fields).
- **Host tools tab (testing):** a searchable "Host tools" tab in the UE4SS window for the host: money, popularity, products, tools, building levels, unlocks, fuel, customers and events, the clock, going to a player, and restoring a backed-up save. Customer rows for each kind (fuel, shopping, garage, car wash, ice cream, toilet, walk-in, a rush) with counts, sending customers home or removing them, and a "Dirt & wear" group: register dirt levels, full or empty bins, litter and stains around you, a clogged car wash, and Dennis. Off by default (`[Debug] HostTools`); `launch-two.ps1` turns it on. `[Debug] HostToolsBackup` names the save backup the restore row puts back.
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
- **Watching checkouts and fill-ups:** other players' register checkouts show item by item: the products on the belt, each one grabbed, bagged or failed, and the counts under the player's name tag. A fill-up shows the litres under their name tag, and the player turns to face the register or the car. Protocol 32 (`CheckoutEvent`, `CheckoutItems`, `FuelProgress`).
- **Station stats:** the host's register, fuel and garage earnings, fuel spent, money earned and spent, and the throw record show for everyone, and what a client does counts in the host's totals once. A client's own stat counters (register, lockpicking, painting, decorations bought) also count on the host, so its challenges see them. Setting `ShareStats`, on by default. Protocol 32 (`StationTotals`, `StationChanges`, `StatAdded`).
- **Register wear:** the register's dirt from scanning and its cleaning with the sponge are the same for everyone, whoever scans or scrubs, and joiners see the host's register as it is. Protocol 32 (`RegisterWear`, `RegisterWorn`), `ShareCustomers`.
- **Car wash:** the pump's water pressure, the car in each bay and its wash are the host's, so a car is paid once and drives off for everyone, whoever washes it, and pump trash comes only from the host. The car's washed look doesn't follow yet. Protocol 32 (`CarWashState`, `CarWashUsed`, `CarWashCar`, `CarWashProgress`, action 101), `ShareCustomers`.
- **Shared unlocks:** features, PC tabs and building parts the host unlocks during a session unlock on clients too. Clients also show the car wash and garage customer notices on the left. Protocol 32 (`UnlockTags`).
- **Host tools unlocks:** raising a building also unlocks it, and new rows unlock the car wash, employees (PC tab, hiring and a camper) or every feature.
- **Host tools building fix:** raising a building by several levels now steps through each level with the game's own upgrade, so its maps load and the building appears (a jump used to set the number and show nothing). "Unlock car wash" and "Unlock all features" also build the car wash, and the garage, if they aren't built.
- **Workers on clients:** the host's workers, from its save or hired during the session, show on clients and move and animate like the host's; a fired worker disappears. Their jobs and wages run on the host only. Protocol 32 (`WorkerSpawn`, `WorkerGone`), `ShareCustomers`.
- **More Host tools rows:** car wash pressure (fill, half, low, empty), removing pump trash, finishing the cars in the bays, and the game's own cheats for skipping objectives, the customer car limit, scuba, windsurfing, party and bar customers, and upgrades ignoring quests.
- **Hiring and scheduling from a client:** the PC's offers are the host's, and a client can hire, set jobs, shifts and autopay, fire and pay workers; the host does it and the client's tabs and HUD list the same workers. Worker skills, earnings, energy and the current shift are copied too. Protocol 32 (`WorkerRoster`, `WorkerEnergy`, actions 140 and 141, three mirror rows).
- **Car wash look and pistol:** a client's copy of a car in the wash starts dirty like the host's and cleans as the host washes it, a client's own spraying cleans it too and cleans the host's car as it goes, holding shift shows the dirt on a client as it does on the host, and only one player can hold the car wash pistol at a time. Each player's spray is drawn stroke by stroke on the other machines, so the same patches come clean everywhere, and the car keeps the host's colour in the wash. Protocol 32 (`CarWashStrokes`).
- **Logging by part:** `[Debug] ExtraLogging` takes a list of parts, such as `shelves,warehouse,locks`, as well as on and off. Shelves, the warehouse and station locks log every change they send, receive and apply.
- **State dump:** "Write state to log" in the Co-op tab, or Shift+F6, writes the session, hooks, entity table, locks, customers, staged checkouts, pending stock and unanswered actions to the log.
- **Network counters:** the Co-op tab's Network section shows packets and bytes in and out per message type, and failed sends. A failed send is now logged.

### Changed
- **The host's own stats:** what a client does no longer adds to the host player's personal stats and achievements; it still counts in the host's challenges.
- **Workers only work on the host:** a client's copies of the host's workers no longer restock, clean, serve or walk on their own; their jobs run on the host. They stand still on clients for now. `ShareCustomers`.
- **Layout checks:** property reads use cached accessors checked against the game's layout. At session start checkout, shelves, the warehouse, the clock, mail and wall paint check the properties they use; if a game update changed one, the feature logs one error and turns off instead of writing to the wrong memory. A client's register checkout no longer writes a basket when the product layout has changed.
- **Quieter logs:** the register and fuel investigation output only appears with `checkout` or `fuel` extra logging, and the fuel cap hooks only run in a session. Each log starts with the mod version, protocol and role, and logs the game build once Steam is up.
- **README:** rewritten for players first, with install, hosting and joining, saves, settings and troubleshooting up front. Build steps moved to `docs/BUILDING.md` and the research tools to `docs/RESEARCH-TOOLS.md`.
- **Fixed after the 2026-12-04 test:** trash bins show the host's fill without emptying the bags in them; a client behind the host's quest catches up instead of waiting; a sandstorm the host ends also ends for clients; an addon map that comes with a building upgrade is no longer reported as a client purchase; the host tools restore reloads the game's save list and loads the restored save.
- **Fixed after the second test:** trash bins are shared again (they were skipped as pieces being placed); a storm the host ends is removed on clients at once; a wall repaint is sent once when finished, never back to the painter, and paint wear no longer resets walls; placed shelves and decorations are found by whether they are held or moving instead of the game's ghost flags, and trash bins moved with the hammer are followed too.
- **Fixed after the third test:** loading a save no longer removes its customers and leaves their cars empty at the pumps (the cleanup of saved player characters caught every customer, since customers share the player looks' base class); long throws into a bin are counted; bins redraw their fill level when the host's level is applied; a client emptying a bin with the trash bag empties it for everyone.
- **Fuel fills by clients are checked:** a client's fill now reports the litres it pumped, and the host caps the money at twice the litres times its own fuel price. The host logs both figures. Protocol 31.
- **Code formatting:** every source file now follows `.clang-format`, and `check-repo.ps1` fails on any difference.

### Fixed
- **HUD side lines:** the "Customer at register", fuel and garage lines are set once when their count changes instead of twice a second, and no longer log a warning in every session. The mod was reading a leftover Blueprint value with the same name as the real count.
- **Resync leftovers:** when a client falls out of step and asks the host for its entities again, it now also forgets the ones the host no longer has, so the two lists match afterwards. Protocol 37 (`EntitiesSynced`).
- **Client register checkouts:** the register's own queue reset every 8 s no longer drops the host's customer from a client's register mid-checkout, and a product left lying at the far end of the belt no longer stops new products coming onto it. The client clears leftover products from the belt when it joins and before each customer, and removes a loose product that blocks the belt.
- **Popularity level-up cutscene on clients:** when the host's station levels up, clients now play the same "station level" cutscene once, after the new award area has loaded, instead of nothing.
- **Customers floating without a car:** a customer whose car the host's game set up a moment late was sent to the others on foot, so they saw the driver sitting in mid-air. The host now sends the car as soon as it has one.
- **Register and fuel notices:** the side lines count a customer only once it reaches the register or pump, as in single player, instead of from when it decides to go there. This also stops the host's lines flickering between the two counts. Protocol 37 (`arrived` in `CustomerTask`).
- **Garage part outlines while holding Shift:** looking at a broken part and away again no longer takes its outline off until Shift is pressed again. This is the game's own bug; the mod puts the outline back while Shift is held.
- **Register dirt on the other machines:** the dirt a player's scans leave on the register belt, and the cleaning with the sponge, now show on everyone's screen; before, only the wear value arrived and the belt stayed clean for the others.
- **New mail notification on clients:** when another player reads a mail, the "new mail" notification on the left of a client's screen now goes away along with the red dot.
- **Garage and car wash notices on clients:** the "waiting at the garage" and car wash lines on the left now appear when the host's car reaches the lift or bay, not when the customer spawns, and go away when it leaves. A finished notice no longer stays on screen, so a second customer no longer shows two lines.
- **Cars pulling into the lift or wash bay on clients:** the last small jump into place, which the host's game makes in one frame after the driver gets out, is now eased in, and the client's own car wash no longer snaps the car first.
- **Registers staffed by a host worker:** a client can no longer start a checkout of a customer one of the host's workers is serving; it gets the game's own "can't use it right now", as on the host. Before, the client's checkout ran and was thrown away. Protocol 33 (`CustomerTask` assistant 255).
- **Workers hired during a session:** a client's PC schedule now shows the jobs of a worker hired after it joined, and the log no longer repeats "a job slot couldn't be made" every second.
- **Firing an unpaid worker:** a client can no longer fire a worker who is still owed wages. The game refuses that in single player and asks you to pay first; the host now does the same.
- **Delivery box put back in the truck:** a client who right-clicks the delivery box back into the host's truck now puts the goods back on the truck for everyone. Before, the host moved them straight into the warehouse while the client still saw them on the truck.
- **Rebinding entities:** an entity the host binds again with the same kind, key and place keeps its actor instead of losing it for a frame.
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
