# Gas Station Simulator Co-op

Play **Gas Station Simulator** together: one station, one wallet, the same customers. A [UE4SS](https://github.com/UE4SS-RE/RE-UE4SS) mod for the Steam version of the game (app 1149620, Unreal Engine 4.27).

[![Latest release](https://img.shields.io/github/v/release/bellaouzo/Gas-Station-Sim-Co-op?include_prereleases&label=release)](https://github.com/bellaouzo/Gas-Station-Sim-Co-op/releases)
[![UE4SS v4.0.0](https://img.shields.io/badge/UE4SS-v4.0.0-blue)](https://github.com/UE4SS-RE/RE-UE4SS)

**[Install](#install)** | **[Host and join](#host-and-join)** | **[What syncs](#what-syncs)** | **[Troubleshooting](#troubleshooting-and-faq)** | **[Contributing](#for-contributors)** | **[Changelog](CHANGELOG.md)**

<!-- Screenshot idea: two players at the same register, or the host and a client side by side,
     with the co-op status bar and a name tag in view. Save it under docs/images/ and link it here. -->

**Status: alpha (0.4.0-alpha).** Hosting and joining work over Steam (invite or room code) or a direct address. Joining loads the host's station, and customers, money, time, shelves and the warehouse are shared, along with the rest of [What syncs](#what-syncs). It has only been tested with two players so far (up to four can connect), and not everything syncs yet.

> [!WARNING]
> This is an early alpha. Back up your saves and expect bugs.

## Requirements

- Gas Station Simulator on Steam, on the game build in the [Compatibility](#compatibility) table.
- [UE4SS v4.0.0](https://github.com/UE4SS-RE/RE-UE4SS/releases).
- Every player needs the **same GSSCoop version and game build**.

## Install

Do this on every player's PC.

1. **Install UE4SS v4.0.0.** Download `UE4SS_v4.0.0.zip` and extract it into `...\Gas Station Simulator\GSS2\Binaries\Win64\`, next to `GSS2-Win64-Shipping.exe`.
2. **Hide the UE4SS window at start.** In `ue4ss\UE4SS-settings.ini`, set `GuiConsoleVisible = 0`. Otherwise the UE4SS window opens before the game's, and the Steam overlay (Shift+Tab, invites) shows up on it instead of the game. Ctrl+O still opens it when you need it.
3. **Install GSSCoop.** Download `GSSCoop-<version>.zip` from [Releases](https://github.com/bellaouzo/Gas-Station-Sim-Co-op/releases) and extract it into `Win64\ue4ss\Mods\`.
4. **Turn it on.** Add the line `GSSCoop : 1` to `ue4ss\Mods\mods.txt`, above the `Keybinds` line.
5. **Set your name.** Start the game once. It creates `ue4ss\Mods\GSSCoop\config\GSSCoop.ini`. Set `Name` there, or in the **Co-op** tab of the UE4SS window (Ctrl+O). Leave it as `Player` to use your Steam name.

When you're done, the game folder looks like this:

```text
GSS2\Binaries\Win64\
    GSS2-Win64-Shipping.exe
    dwmapi.dll
    ue4ss\
        UE4SS-settings.ini
        Mods\
            mods.txt
            GSSCoop\
                dlls\main.dll
                ui\                  (the HUD icons)
                collect-logs.ps1
                config\GSSCoop.ini   (after the first start)
```

Building from source instead? See [docs/BUILDING.md](docs/BUILDING.md).

## Host and join

Both menu buttons are in the game's main menu. The **Co-op** tab of the UE4SS window (Ctrl+O) has the same choices.

| | Host | Join |
|---|---|---|
| **Steam friends** | **Host co-op**, then **Host: invite Steam friends**. Steam's invite dialog opens. In game, **F6** does the same. Or **Host: new game** to start a new game and host it from the start (pick the map; hosting starts during the intro). | **Join co-op**, then **Join a Steam friend**. Accepting a Steam invite, or **Join game** in the Steam friends list, works too. |
| **Room code** | **Host co-op**, then **Host: room code**. A 6-character code shows at the top of the screen and is copied to the clipboard. | **Join co-op**, then **Join with a room code**. Type the host's code and press **Join**. |
| **Direct address** | Host either way. With `Method=Auto` or `Direct`, the host also takes direct connections on UDP 7777. | Set `HostAddress` and press **F8** in game. See [Playing without Steam](#playing-without-steam). |

- Hosting loads your latest save and starts hosting. **Host: new game** starts a new game instead and hosts it from its intro. F6 works during the intro too.
- A room code lets anyone with the code join over Steam, friend or not.
- Steam connects you through Valve's relay, so nobody needs to open ports.

### What happens when you join

Joining downloads the host's save and loads it straight away, from the main menu or in game, so you see the host's station. You don't need a save of your own. If the host is still watching the new-game intro, the status says so. If you joined from the main menu, your game starts a new game too, so you watch the same intro, and the host's world loads once it's over. If your own intro is playing when you join, the join waits for it to end. If the direct load fails and you have a save of your own, the mod loads it through the menu's Continue instead. Your own saves are put back when you leave (see [Your saves](#your-saves)).

### Starting a new game together

1. The host picks **Host co-op**, then **Host: new game**, and the base map. The intro plays and the invite dialog opens.
2. The friend joins from the main menu as usual. Their game starts a new game too, so both watch the intro.
3. When both intros are over, the friend loads the host's world and you play the tutorial together. Either player can do each tutorial step.

### Leaving

- Press F6 or F8 again, or **Leave** in the Co-op tab, to end the session.
- **When the host leaves** (stops hosting, goes to the main menu, loads another save, closes the game, crashes or loses its connection), every client gets a message and is sent back to the main menu with its own saves back in place. The world it was in is the host's and isn't kept.
- If a game closes, the others see it right away. A crash or a dropped connection takes 5 to 10 s.
- **If your connection drops** (rather than you leaving), the host keeps your player slot for 5 minutes. Your game goes back to the main menu and tries to rejoin every 15 s, showing "Rejoining... (Esc to stop)", and puts you back where you were. Press Esc to give up. If your game crashed, start it again and join the same host within 5 minutes to get your slot and player number back.

### On screen

| Key or place | What it does |
|---|---|
| Top centre | Status bar (with the room code when hosting by code), and messages for joins, leaves and errors under it. |
| Over players | Names above other players, and a marker at the screen edge for players out of view. |
| **Left Alt** (hold) | Player list with ping. |
| **F6** | As host: open Steam's invite dialog. Press again to end the session. |
| **F8** | Join `HostAddress` without Steam. Press again to end the session. |
| **Ctrl+O** | The UE4SS window. Its **Co-op** tab hosts, joins, leaves, sets your name and room code, and lets the host kick players. |
| **Shift+F6** | Write the session's state to the log, for bug reports. The Co-op tab's **Write state to log** button does the same. |

### Playing without Steam

For LAN play, or two copies of the game on one PC:

- Set the host's IP as `HostAddress` under `[Connection]` in `GSSCoop.ini`, and press **F8** in game.
- The host must allow UDP 7777 through the firewall, and forward it on their router for internet play.
- `Method=Direct` turns Steam off.
- A host whose port is open to the internet should set `RoomCode` in `GSSCoop.ini` (or **Room code** in the Co-op tab). Then only players who enter the same code can join or download the save. Friends joining through Steam get it automatically. Letter case doesn't matter.

## Your saves

Your own saves are safe as a client. Joining backs up your saves before the host's save is written beside them and over your saves for the same map. They are put back when you leave, and again before the next map loads.

- Anything the game saves while you're joined, or after you leave but before you return to the menu or load a save, is moved to `%LOCALAPPDATA%\GSS2\Saved\GSSCoop\set-aside\` rather than deleted.
- If the game closes mid-session, the backup is put back the next time you start it with GSSCoop installed.
- Quick load (F9) is off for clients while joined.
- Two copies of the game on one PC share one save folder, so saves the host makes while a local client is joined are set aside too.
- Turn this off with `ProtectMySaves=off` in `GSSCoop.ini`.

## What syncs

Current as of protocol 43. Each row can be switched off in the `[Sharing]` part of `GSSCoop.ini` with the setting in its last column. Everything is on by default.

### Players and the session

| What | How it works | Setting |
|---|---|---|
| The station itself | Joining loads the host's save first, so the building, repairs, upgrades, decorations, trash, stock and quest or tutorial progress start out as the host's. Your own saves are backed up and put back when you leave. Changes made after that sync as the rows below describe. | `LoadHostStation` |
| Player positions | Remote players show up as characters that walk where they walk, in a look no customer uses. Each player gets a fixed look by player id. A pump nozzle another player holds moves with them, sits in the car while they fuel and goes back to the pump when they put it down. | `ShowOtherPlayers` |
| Time of day | The host's clock, day and sun. Clients snap to it when 2 or more game minutes off. | `ShareTime` |
| Pausing | The pause menu (ESC) no longer stops the shared world while you're in a session. | `KeepPlayingWhenPaused` |
| Quests | The host's quest lines, objectives and counts show for everyone. A client's own progress on a player objective (buying, clearing trash, reading a mail, ordering fuel, hanging the painting) is made in the host's game, and rewards are paid once, by the host. A client's game never finishes a quest step on its own, so it can't run ahead of the host. Customers served by a client count once, through the host's game. Story events that quests start (station power, the prologue loan deadline, the first employee offers) exist for everyone. Quest cutscenes play to the end on every screen. | none (always on) |
| Story moments | Phone calls play for every player, widget and voice, and the phone booth rings for everyone. The quest 32 biker scene plays for every player once they're free (skipped after 2 minutes), and the VIP's quest marker shows for everyone. A client's call or scene goes through the host. | none (always on) |
| Prologue loan | The host's credits and loan deadline show for every player (quests 29 to 32). A client paying the loan on the PC is paid by the host, once. Only the host can take a new loan. | `ShareMoney` |
| Timed challenges | The host's game picks each timed challenge and its timer; the same challenge, count and time left show on every screen, and it ends for everyone when the host's does. Clients never start their own. Quest challenges count the host's amounts. | none (always on) |
| Mail | Mail the host has is added for a client that lacks it, and mail read on the PC by any player is read for everyone, and the new mail notification goes away once nothing is unread. A player who joins later gets the read mail. | `CopyHostValues` |
| Popularity | The host's popularity level and progress, copied every second; a change the client's own game makes is put back. A client's own littering or hurting a customer costs popularity in the host's game instead, so it counts for everyone. The number by the cash on a client's HUD follows it with the right up or down animation, level-up rewards are paid once, by the host, and clients see the host's level-up cutscene. | `CopyHostValues` |
| Desync check | Every 10 s the host sends a summary of money, time, entities, shelves, the warehouse and the fuel tank. A client whose game stays different on a part for two checks logs it and gets that part from the host again. | none (always on) |

### Customers and money

| What | How it works | Setting |
|---|---|---|
| Customers | The host's game spawns every customer and car. Clients show the same ones, walking, driving and animating like the host's (walk-ins included), with the same speech bubbles, happy and angry faces and missing-product icons, and know what each is doing and in what order they reached each station. A customer hit by something a client throws reacts for everyone, since the hit lands on the host's customer. A client can check out the host's customers at its register and fuel them at a pump; the host pays and the customer reacts and leaves on both screens. While a client checks out a host customer, the host's game marks that customer as being served by the client. The money for a client's fuel fill still comes from the client's game, capped by the host at twice the litres times its own price. With `ShareCustomers=off` each player gets their own customers instead. | `ShareCustomers`, `ServeSharedCustomers`, `RepeatHostEvents` |
| Customer cars | A parked car's doors, fuel cap and hood can be used on every machine, and its lamps, alarm and open hood match the host's. A client opening or closing the hood does it on the host's car. | `ShareCustomers` |
| Money | One wallet for the session, owned by the host. Sales and purchases on any machine show for everyone, and the "+$" popup for each customer's payment shows on every screen. | `ShareMoney`, `ShareCustomers` for the popup |
| Station stats | The host's register, fuel and garage earnings, fuel spent, money earned and spent, and throw record are copied to everyone. What a client's own game adds is sent to the host and counted once, and a client's stat counters (register, lockpicking, painting, decorations) also count in the host's challenges. A register checkout, fill or hand wash a client does counts in that client's own player stats and achievements, not the host's. The PC's daily economy charts show the host's numbers on every machine, players who join later too. | `ShareStats` |
| Registers and pumps | One player at a time per register and per pump. | `OnePlayerPerStation` |
| Watching checkouts and fill-ups | The player at a register or pump streams its belt products and counts (or litres) through the host. Everyone else sees look-only copies of the products on their own counter, the counts under the player's name tag, and the player facing the station. A player at a register stands behind it where a cashier would, and its belt runs, with its sound, while they hold Shift. | `ShowOtherPlayers` |
| Trunk loot | Clients see the same loot, money and lock in the trunks of the host's cars, and can pick and loot them. Each trunk is looted once, by whoever gets there first; its money goes into the shared wallet once. This includes the trunk placed in the level for the tutorial (quest 24): the host opens it, and the player who picked it gets the loot. A client's failed pick sets off the car's alarm and sends its customer home on every machine. | `ShareCustomers` |
| Tools bought on the PC | When one player buys a tool in the PC Tools tab (the tutorial's trash bag and paint roller, the broom, hammer, airbrush or vacuum), every player gets it with the game's new item popup, players who join later too. Only the buyer pays. Which tools are for sale follows the host's game (`CopyHostValues`). | always |
| Key items in the level | When one player picks up the tutorial's jerry can, lockpick or warehouse key, every player gets one and the pickup is gone everywhere, for players who join later too. Each jerry can keeps its own fuel. | always |
| Random events | The host's sandstorm reaches clients, with its sand ruins in the same places, and a ruin dug away on the host goes for everyone. Tourist buses come as the host's customers. Dennis, the graffiti artist, shows on clients walking to the same walls and spraying, a client can hit him, and his stink bomb can hit any player near him. Clients never roll their own events. | `ShareCustomers` |

### Shop and stock

| What | How it works | Setting |
|---|---|---|
| Shelves | Restocking, placing items by hand and sales change the same shelves for everyone. | `ShareShelves` |
| Warehouse | Unloading a delivery or taking stock out changes one shared warehouse. | `ShareWarehouse` |
| Deliveries | The host's products truck arrives for everyone. Any player can open its doors, and one player takes the pallet: the first to click the crate gets it and carries it to the warehouse, and everyone sees it carried. The goods are counted once, even if the carrier leaves. A client's own order goes to the host, which sends a truck for it (straight into the warehouse if none comes within 90 s). While a truck is on the road a client can't order, and is told so. | `ShareCustomers`, `ShareWarehouse` |
| Products in hand | A product someone takes off a shelf or out of stock moves with them on everyone's screen, and when they drop or throw it, it lands where it landed for them. Anyone can pick it up again, but only one player can hold it at a time. | `ShareItems` |

### Fuel

| What | How it works | Setting |
|---|---|---|
| Fuel prices | One fuel price for everyone. Any player can change it on a price board: a client's change is made by the host's board, so the pumps close and reopen only in the host's game. Every player's price signs show the price in use, and clients are brought back to the host's prices every second. | `CopyHostValues`, `RepeatHostEvents` |
| Fuel tank | One station fuel tank for everyone. Fuelling a car drains it on every screen, and a tanker fills it for everyone. A client can open the tank's valve for the host's tanker and sees its hose, its marker on the valve and its pour. A client's own fuel order goes to the host, which sends a tanker for it (straight into the tank if none comes within 90 s). The airport tank isn't shared. | `ShareFuelTank` |

### Building, tools and upkeep

| What | How it works | Setting |
|---|---|---|
| Upgrades and bought areas | Building upgrades from the PC tech tree happen in the host's game, paid once from the shared wallet, and everyone sees the new level, its rooms and its cutscene. Sectors, decorations and campers bought on the PC show for everyone with their sublevels. Owned decorations hidden or shown again in the PC's decoration list are hidden or shown for everyone, and extra features (the automatic valve) are copied from the host. A player who joins later gets the host's current levels and areas, even ones bought since the host's last save. A client's decoration and camper purchases are paid by the host, once, even if two players buy at the same moment; purchases the host can't check (workshops, warehouses, decorations needing blueprint items) still run in the client's game and are copied to the host. Sectors and outdoor decorations a client buys count for quests and challenges, and the decorations-bought stat goes to the buyer. | `ShareBuilding` |
| Placing shelves and decorations | Shelves and decorations placed, moved or stored with the hammer show for everyone at the same spot, whoever did it; a client's placing is done by the host. Only the final spot syncs, not the preview while you aim. A moved shelf keeps its stock. A player who joins later gets the current layout. Walls, windows, doors and pillars swapped with the hammer change for everyone, a client's swap included, and a joiner gets them too. | `ShareBuilding` |
| Wall paint | Painting a wall with the roller, plain, metallic or wallpaper, shows on every machine, whoever paints it. The host keeps each wall side's colour and paint wear, and a player who joins later gets the current colours. | `ShareBuilding` |
| Station power | The generator is the host's. A client's click is made by the host, and every machine powers on through the game's own power event, so lights, the PC and the arcade work for everyone. | `ShareDoors` |
| Doors and switches | The warehouse door lever, the warehouse side door, the station's open sign, the car wash levers and the sewer doors and switches follow the host's game. A client's click is made by the host's own door or lever, so a delivery truck drives in whoever opens the warehouse. A locked side door is unlocked for everyone by whichever player has the key. | `ShareDoors` |
| Tools in hand | The tool another player holds (trash bag, broom, jerry can, hammer and the rest) shows in their character's right hand, and moves when they use it (sweeping, painting, hammering). Only its look is shared. | `ShareItems` |
| Garbage truck | A client's garbage truck order on the PC is made by the host, which queues its truck and tells its quests. A second order while one is coming is refused with a message. | `ShareCustomers` |
| Trash and dirt | Litter, footprints and other dirt, and full trash bags, are the host's: everyone sees the same pieces and the same dirt meters, and cleaning one up removes it for everyone. Trash and bags in hand show for everyone like products. Trash bins show the same fill for everyone and can only be emptied once. Graffiti looks the same everywhere, and painting over it removes it for everyone. | `ShareCustomers` |
| Car wash | The pump's water pressure, the car in each wash bay and its wash progress are the host's. Pump trash appears once, from the host. A client can wash a host customer's car with the pistol, and the host pays once and the customer leaves for everyone. Only one player can hold the car wash pistol at a time. Each player's spray cleans the same patches of dirt on every machine, the car keeps the host's colour, and holding shift with the pistol shows the dirt on clients too. Everyone sees the pistol in the hands of the player holding it, its nozzle, and its water spray and sounds while they fire. | `ShareCustomers`, `OnePlayerPerStation` |
| Lottery machine | The host's machine runs the only lottery round. Any player can use its screen: a client's button presses are made on the host's screen, so the stake is paid once and the payout happens once, and every player sees the same page, preset, timer, earnings, winner and lights. Tickets are sold by the host's customers. | `ShareCustomers` |
| Workers | The host's workers show on every machine, standing, walking and animating where they do on the host, including ones hired during the session. Their jobs and wages run on the host only. A client can hire, set jobs and shifts, fire and pay from its PC, and the PC tabs list the same workers with the same offers, shift, pay owed, skills and energy. | `ShareCustomers`, `CopyHostValues` |
| Unlocks | Features, tabs and buildings the host unlocks during a session (from quests or upgrades) unlock for everyone. | always on |
| Register wear | The register gets dirty from scanning and is cleaned with the sponge the same way for everyone. Whoever scans or scrubs, the host keeps the value, and a player who joins later sees it. | `ShareCustomers` |
| Register totals | The "Products Scanned" count and average scan time in the register minigame count every player's checkouts at that register and read the same for everyone. The host keeps them. | `ShareCustomers` |
| Garage repairs | A repair customer's broken parts are the host's, so every player sees the same parts to fix. Any player can raise the lift and fix a part with the right replacement, and a part someone is repairing can't be clicked by anyone else; a client's fix is made in the host's game, which pays once when the job is done, and everyone's lift moves with the host's and shows the job's countdown. | `ShareCustomers` |
| Watching garage repairs | While a player is in a repair minigame, everyone else sees its pieces (the new wheel and its screws, the mirror, the bottle, the battery...) move at the car, the car's own piece hidden while it is off, "Repairing ..." under the player's name tag, and the player facing the part. Look only. | `ShareCustomers` and `ShowOtherPlayers` |
| Rudy the digger | One player drives Rudy at a time; anyone else pressing F on it while it's taken gets nothing. Everyone sees it drive, raise and lower its bucket, fill and empty it with the pour-out animation, and roll to a stop where the driver left it, with the driver's overheat. Rudy's fuel is the host's: driving and jerry can pours by any player count once on the host, so the fuel quests finish for everyone, and every player sees the same level, also while Rudy is parked. The dunes it digs shrink for everyone, and a player who joins later gets each dune as dug. The reset button works only while nobody is driving. While you drive, the others see Rudy's own driver at the controls instead of your character standing where you got in. | `ShareVehicles` |

### Not synced yet

- **What tools do.** Other players' tools show in their hands and move when used, but tool effects beyond trash, dirt and wall paint stay in the user's own game.
- **Airport fuel tank and airport fuel orders.** Only the gas station tank is shared.
- **Garage repairs in a client's stats.** A repair a client does counts only in the host's player stats. A client's own tracked spending reaches the host's totals but not the host's PC charts.
- **Tip stats from a client's pump fills.** If the game counts a pump tip natively, a client's tips may be missing from the host's tip count.
- **The garage repair timer and the lift's screens on clients.** The repaired parts, who is repairing which part and what their minigame shows, the lift's movement and the start countdown are shared.
- **Rudy's wheels and engine effects on other machines.** Rudy moves, turns and works its bucket, but its wheels don't spin and its exhaust, boost and overheat glow show only for the driver. Towy (DLC) has only the seat lock and the pose, untested.
- **Roofs, floors and register queue points changed with the hammer.** Wall swaps are shared, but these reach another player only through the host's next save, so a joiner misses changes made since then.
- **Leaving a client's lockpick minigame with Escape.** The game may empty the trunk's items then, and that happens only on that client.
- **Loans taken from the bank tab after the prologue.** Only the host can take one, and their deadline event isn't shared.
- **Where the quest 32 scene plays.** It plays where each player stands, not at the trigger. Another player's call widget closes only on their own screen.
- **Saves.** Only the host's world is saved. What clients change goes into it, and things still in a client's hands are saved once they're put down. A client's own position, tools, trunk cards, stats and achievements aren't kept (a client that drops and rejoins within 5 minutes gets its place back, but what it held went back to the host), and a save made right before the host quits misses whatever a client is still holding. Clients' own saves are protected (see [Your saves](#your-saves)), and quick load (F9) is off for them while joined.

## Compatibility

| GSSCoop | Game build (Steam) | UE4SS | Protocol |
|---|---|---|---|
| 0.4.0-alpha | 22000268 | v4.0.0 (`30afe5ff`) | 43 |
| 0.3.0-alpha | 22000268 | v4.0.0 (`30afe5ff`) | 37 |
| 0.2.0-alpha | 22000268 | v4.0.0 (`30afe5ff`) | 30 |
| 0.1.0-alpha | 22000268 | v4.0.0 (`30afe5ff`) | 23 |

Both players need the **same GSSCoop version and game build**. The host turns away a different protocol, mod version or game build with a message. Different DLCs are allowed, with a warning, but DLC content isn't synced.

## Settings

All settings live in `ue4ss\Mods\GSSCoop\config\GSSCoop.ini`, created on the first start. Every setting in the file has a line explaining it, and switches take `on` or `off`. Delete the file to get the defaults back. Your name, the room code and the connection method can also be set in the **Co-op** tab of the UE4SS window (Ctrl+O).

| Setting | Section | What it does |
|---|---|---|
| `Name` | `[Player]` | Your name, shown to the other players. `Player` uses your Steam name. |
| `Method` | `[Connection]` | `Auto` (Steam and direct), `Steam` (Steam only) or `Direct` (IP address only, no Steam). |
| `HostAddress` | `[Connection]` | The host to join without Steam with F8. |
| `Port` | `[Connection]` | The UDP port to host on and connect to. 7777 by default. |
| `RoomCode` | `[Connection]` | Hosting: only players with this code can join. Joining: the host's code. |
| `ProtectMySaves` | `[Game]` | Back up your saves when you join and put them back when you leave. |
| `ShowHud`, `ShowNameTags` | `[Screen]` | The status bar, messages and player list, and the names above players. |

The `[Sharing]` switches are listed in [What syncs](#what-syncs). A file from 0.1.0-alpha is moved to the current names on the next start, with your values kept. The old one stays beside it as `GSSCoop.old.ini`.

## Troubleshooting and FAQ

<details>
<summary><b>The Steam overlay or invite dialog opens on the wrong window</b></summary>

Set `GuiConsoleVisible = 0` in `ue4ss\UE4SS-settings.ini` ([Install](#install) step 2). With the UE4SS window open from the start, the overlay opens on it instead of the game.

</details>

<details>
<summary><b>Joining waits for the intro</b></summary>

When the host has just started a new game, its world is sent once its intro ends (about a minute). From the main menu you watch the intro too; the host's world loads right after.

</details>

<details>
<summary><b>I can't reach the host</b></summary>

You get a message after about 5 s (direct) or 15 s (Steam). Check that both players have the same GSSCoop version and game build (see [Compatibility](#compatibility)). Over Steam, nobody needs to open ports. For a direct address, the host must allow UDP 7777 through the firewall and forward it on their router for internet play.

</details>

<details>
<summary><b>Where did my saves go?</b></summary>

They are put back when you leave the host's session. Saves the game made while you were joined are in `%LOCALAPPDATA%\GSS2\Saved\GSSCoop\set-aside\`. If the game closed mid-session, start it again with GSSCoop installed and the backup is put back. See [Your saves](#your-saves).

</details>

<details>
<summary><b>Can we use different DLCs?</b></summary>

Yes, with a warning, but DLC content isn't synced.

</details>

<details>
<summary><b>How many players can play?</b></summary>

Up to four can connect. Only two-player sessions have been tested so far.

</details>

<details>
<summary><b>Something changed on the host but not for me</b></summary>

Check [Not synced yet](#not-synced-yet). Some changes, such as hiring employees, only reach a client through the host's save: they show up on the next join after the host has saved.

</details>

### Reporting a problem

Right-click `ue4ss\Mods\GSSCoop\collect-logs.ps1` and choose *Run with PowerShell*. It zips the UE4SS, GSSCoop and game logs (and the newest crash report) into `gsscoop-logs-<date>.zip` on your Desktop. Attach that zip to a new [issue](https://github.com/bellaouzo/Gas-Station-Sim-Co-op/issues) with the steps that led to the problem.

For things that get out of step, such as shelf stock, press **Shift+F6** on every machine while it's wrong, before collecting the logs. More detail can be turned on with `ExtraLogging` under `[Debug]` in `GSSCoop.ini`: `on`, or a list of parts such as `shelves,warehouse,locks`.

## Uninstall

Delete `ue4ss\Mods\GSSCoop\` and its line in `mods.txt`. To remove UE4SS too, delete `dwmapi.dll` and `ue4ss\`, or run Steam's *Verify integrity of game files*.

## For contributors

GSSCoop is a C++ UE4SS mod with its own host-authoritative sync layer over ENet and Steam (see [ADR 0001](docs/adr/0001-custom-sync-layer.md)). To build it:

```powershell
.\scripts\build.ps1 -Tests          # off-game unit tests
.\scripts\build.ps1                 # GSSCoop.dll
.\scripts\deploy.ps1 -Mod GSSCoop   # copy it into the game
```

| Doc | What's in it |
|---|---|
| [BUILDING.md](docs/BUILDING.md) | Tools, submodules, building, testing two instances, checks and packaging. |
| [RESEARCH-TOOLS.md](docs/RESEARCH-TOOLS.md) | UE4SS dumps, FModel, GSSTracer and CoopProbe for finding out how the game works. |
| [GAME-UPDATE.md](docs/GAME-UPDATE.md) | What to check and update when Steam updates the game. |
| [ARCHITECTURE.md](docs/ARCHITECTURE.md) | How the mod is put together. |
| [CONVENTIONS.md](docs/CONVENTIONS.md) | Repo layout, size limits, C++ style and mod practices. |
| [protocol.md](docs/protocol.md) | The wire format and protocol version. |
| [systems/](docs/systems/README.md) | One page per game system, and [ADDING.md](docs/systems/ADDING.md) for syncing a new one. |
| [CHANGELOG.md](CHANGELOG.md) | What changed in each version. |

### Repo layout

| Path | What it is |
|---|---|
| `mod/GSSCoop/` | The UE4SS **C++** mod. Its layers are `src/core` (pure), `net` (ENet and Steam), `platform` (config, saves, Steamworks), and `game` (UE4SS). |
| `mod/common/` | Code shared by the C++ mods: clock, window focus, INI helpers. |
| `mod/GSSTracer/` | A research **C++** mod that logs which game functions run when you do something. |
| `mod/tests/` | Off-game unit tests for every mod's pure code. |
| `mod/CoopProbe/` | The UE4SS **Lua** research mod used for the feasibility spike and the dumps (see `docs/findings.md`). |
| `external/` | Pinned submodules: RE-UE4SS v4.0.0 and ENet v1.3.18. Never edit these. |
| `scripts/` | `build`, `deploy`, `package`, `launch-two`, `smoke-test`, `check-size`, `check-repo`, `net-override`, `collect-logs`, `dump-game`, `new-system` |
| `docs/` | Building, research tools, architecture, conventions, protocol, findings, system pages, ADRs |
