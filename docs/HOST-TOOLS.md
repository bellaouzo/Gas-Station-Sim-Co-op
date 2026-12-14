# Host tools

A debug tab in the UE4SS window (Ctrl+O), next to the Co-op tab, for reaching any feature or test setup without playing up to it. Turn it on with `[Debug] HostTools = on` in `GSSCoop.ini` (or `GSSCOOP_HOST_TOOLS=1`). Rows run in the host's own game, so clients follow through the normal syncs; a client sees the tab but can't use it. Every row writes one line to the tab's log and to `UE4SS.log` (`[GSSCoop/tools]`), saying what it did and, where it matters, what a client has to do.

The search box matches names and descriptions, and initials ("ast" finds "Automatic car wash"). Rows with an amount use the step buttons next to them. Code: `mod/GSSCoop/src/game/tools/` (one `*Tools.cpp` per group below), rows built in `HostTools.cpp`.

## Quick recipes

| To test | Rows |
|---|---|
| Station painting order | Unlocks, Unlock station painting (raises the gas station to 5); Money, + $10,000; reopen the PC Services tab |
| Garbage truck order | Unlocks, Unlock garbage truck order; reopen the PC Services tab |
| Bank loan | Unlocks, Unlock bank loan; reopen the PC Services tab |
| Car wash pump trash (sewer) | Unlocks, Unlock car wash; Unlocks, Open the sewer; Dirt & wear, Clog the car wash; World, Teleport to the car wash pump room |
| Automatic car wash | Unlocks, Automatic car wash (car wash to level 5); Dirt & wear, Switch the automatic car wash on; Customers, Car wash customer |
| Rudy and riding along | Unlocks, Unlock Rudy (digger) and fill its fuel; Customers, Spawn a sand dune for Rudy |
| Sticker designs | Unlocks, Unlock airbrush; Money, + $10,000; the gas station level each design needs (Upgrades row) |
| Hammer (walls) | Unlocks, Unlock hammer; Upgrades, the gas station to level 3 |
| Tech tree purchase (achievements) | Unlocks, Upgrades ignore quests (tech tree); Money, + $10,000 |
| Three workers on this shift | Unlocks, Unlock employees; Unlocks, Buy another caravan (twice); open the PC Employees tab once; Customers, Hire a worker on this shift (three times) |
| Fire test (unpaid worker) | Customers, Owe wages to every worker |

## Rows

### Money & stats (`EconomyTools`)

- **+ $10,000**, **Money**, **Remove money**: the shared wallet.
- **Popularity**, **Max popularity**: popularity level and progress.

### Items (`ProductTools`)

- **Restock everything**: the warehouse gets some of every unlocked product.
- **One row per product**: that product into the warehouse.
- **One row per tool**: the tool into your hands.

### Upgrades (`BuildingTools`)

- **One row per building** (Gas Station 1, Car Wash Building, Garage, Warehouse, ...): raises it one level at a time through the game's own upgrade, up to the amount. Clients follow through the building sync. The gas station goes to level 5, as the tech tree takes it, though the game stores 3 as its top level.

### Unlocks

- **Unlock car wash**, **Unlock garage**, **Unlock employees (PC tab and hiring)**, **Unlock all features** (`BuildingTools`): the unlock tags, plus the car wash or garage built to level 1 and the first caravan.
- **Unlock station painting (PC Services)** (`FeatureTools`): the Services and StationPainting tab tags, and the gas station raised to level 5, which the painting card checks.
- **Unlock garbage truck order (PC Services)**, **Unlock bank loan (PC Services)** (`FeatureTools`): the Services tab tag and the card's own tag.
- **Open the sewer (car wash pump room)** (`FeatureTools`): the sewer door, manhole, pump trash and trash highlight tags, and opens the manhole by the car wash and both sewer doors.
- **Automatic car wash (car wash to level 5)** (`FeatureTools`): the car wash tags and the car wash raised to level 5, where `CarWash:IsAutomaticUnlocked` is true.
- **Unlock Rudy (digger) and fill its fuel** (`FeatureTools`): the Digger tag and Rudy's tank to full.
- **Unlock hammer (wall editing)**, **Unlock airbrush (stickers, sticker designs)** (`KeyItemTools`): the tool on the host's tool wheel for free. Clients buy their own in PC Tools.
- **Unlock the lottery machine** (`LotteryTools`): buys the section it stands in.
- **Buy another caravan (worker bed)** (`BuildingTools`): the next camper, without its station level.
- **One row per decoration, sector and camper** (`BuildingTools`): unlocks that map for free.
- **Upgrades ignore quests (tech tree)**, **Upgrades follow quests again** (`CheatTools`): the game's own cheat; tech tree nodes still cost money.

### Fuel (`EconomyTools`, `EventTools`)

- **Fill fuel tank**, **Station fuel**, **Empty fuel tank**, **Fuel tank to half**, **Fuel tank almost empty**: the station tank.
- **Call a tanker**, **Order fuel, free**: the pending fuel and its tanker.

### Customers & events

- **Fuel, Shopping, Garage, Car wash, Ice cream, Toilet customer**, **Customer rush**, **Walk-in customer**, **VIP customer**, **Party bus**, **Tow truck** (`CustomerTools`): spawn them now.
- **Send customers home**, **Remove all customers** (`CustomerTools`).
- **Scuba, Windsurfing, Party, Bar customer**, **Skip objectives**, **Raise car limit**, **Lower car limit** (`CheatTools`).
- **Garage customer on a lift** (`GarageTools`): a repair car parked on a free lift, ready to raise.
- **Hire a worker on this shift** (`WorkerTools`): hires through the PC's hire card, so open the PC Employees tab once first. Needs a free caravan. The new worker gets the current shift, and its job goes restocking, cleaning, the register in turn. When the card's worker is already hired it hires another worker class.
- **Owe wages to every worker (autopay off)** (`WorkerTools`): autopay off and 50 owed per worker, so firing is refused until they are paid.
- **Start sandstorm**, **End sandstorm**, **Remove every sand dune** (`EventTools`). The last one removes the world's own dunes too.
- **Spawn a sand dune for Rudy** (`FeatureTools`): a dune at the free sandstorm spawner nearest the host.
- **Send Elvis**, **Send thief**, **Clean the station**, **Skip quest**, **Call delivery now**, **Call the delivery truck** (`EventTools`).
- **Sell a lottery ticket** (`LotteryTools`).

### Dirt & wear

- **Clean all registers**, **Registers half dirty**, **Registers almost blocked**, **Registers blocked** (`MaintenanceTools`).
- **Fill all trash bins**, **Empty all trash bins**, **Drop litter around you**, **Dirt stains around you** (`MaintenanceTools`).
- **Clog the car wash** (`MaintenanceTools`): trash into the car wash pump.
- **Send Dennis** (`MaintenanceTools`): the graffiti vandal comes now.
- **Fill car wash pressure**, **Car wash pressure to half**, **Car wash pressure low**, **Empty car wash pressure**, **Remove pump trash**, **Wash the cars in the bays now** (`CarWashTools`).
- **Switch the automatic car wash on** (`CarWashTools`): pulls each wash station's auto lever as the host. Works from car wash level 5.
- **Fill garage shelves**, **Fix the cars on the lifts** (`GarageTools`).

### World & time

- **Skip to morning**, **Add hours**, **Set time to noon / evening / night** (`WorldTools`).
- **Start a timed challenge**, **Complete the challenge**, **Run out the challenge timer** (`ChallengeTools`).
- **Add a mail** (`MailTools`): the next uncle mail, unread.
- **Teleport to the car wash pump room** (`FeatureTools`): the host only; the way out is the manhole ladder.

### Players (`WorldTools`)

- **Go to <player>**: teleports you next to them.

### Saves (`SaveTools`)

- **Restore test save** and **Restore <backup>**: puts a `SaveGames` backup back and loads it. Works from the main menu too.

## Notes

- **PC cards are read when a tab is built.** After an unlock row, click another PC tab and back, or close and reopen the PC. Clients get the tags at once through the unlock sync and do the same on their PC.
- **Raising a building takes a few seconds per level.** The final line ("... is now level N") comes when the last level's maps have loaded.
- **Hiring goes through the game's own hire card**, so the PC Employees tab must have been opened once in this session.
