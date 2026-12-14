# Customer satisfaction, tips and complaints

> **Status:** syncing. Station popularity, the mood face over each customer, the complaint bubble and voice and the missing-product icon sync (protocol 33); a client's own popularity changes are put back and its dirt overlaps and level-up rewards skipped. Client-caused popularity, the "+$" popup on clients and the HUD animation sign (protocol 36). A client's pump tip now reaches the host's challenges as `StatAdded` (no wire change; the pump's tip rule was read from the exe). The pump tip popup shows on every player's screen (`FuelTip`). Trace-pending: register tip sizes and whether the register's `TotalMoney` includes them, the angry `Count`, dirt and trash moods, what a client changes locally.
> **Sources:** `research/traces/2026-12-01_register-checkout-params.log`, `2026-12-01_register-checkout.log`, `2026-12-01_customer-visit-angry.log`, `2026-12-01_fuel-up-with-payment.log`, `2026-12-03_host-station-open.log`, `2026-12-02_fuel-price-board-apply-reset.log`; dump build `research/dumps/build-22000268-full` (`CXXHeaderDump`, `UHTHeaderDump`, `bytecode/`); the shipping exe (Steam build 22000268) for `AFuelStation::FinishFuelMiniGame`. Builds on `money.md`, `customers.md`, `shop.md`, `fuel.md`, `maintenance.md`, `stats.md`, `quests.md`.
> **Needed by:** "Satisfaction, tips and complaints".

## Summary

A customer's mood in this game is not a meter on the customer. Each served or failed visit (and some events like dirt, trash or the toilet) changes **station popularity** by a point through `GSSGameState:UpdateHappyAngry`, and the HUD bar and a small face over the customer react to that call. Tips are a bonus that the register and pump minigames compute natively and show in a notification. There is no complaint system: a "complaint" is the angry voice line and text bubble a customer plays when its task fails, plus the popularity point lost.

In co-op the host owns popularity, and the visit outcome is already settled on the host (`RemoteCheckout`). What's missing is mostly what other players see (the face over a customer) and clients changing their own copy of popularity.

Key findings:
- **Popularity lives on `URenownPopularity`** and syncs through the field mirror (`mod/GSSCoop/src/game/mirror/MirrorTables.cpp:13-17`), refreshed on the client with `UpdateHappyAngry(Count=0)`.
- **Tips are not computed in `Task Result`.** The register passes `TipMoney` to `CashShop_BP_C:UI_EndOfMinigameNotification`, the pump fires `FuelStation_Bp_C:OnExtraMoney(ExtraMoney)`; both are called from native code (`ACashShop`, `AFuelStation:FinishFuelMiniGame`) and only show `MAIN_NOTIFICATION_C`.
- **`FuelMiniGame_C.Tip` is not money.** It is a `UMiniGames_Tutorial_C*` (`FuelMiniGame.hpp:31`), the minigame's hint widget. **`GSSPlayerCharacter:TipAction_Pressed` and the `OnTipAction` delegate are the hint key** too (see Classes).
- **Neither `EEconomyDetailedYieldType::TIPS` nor `EGSS_Stat::TIP_TIMES` shows up in any trace as a UFunction call.** No `AddMoney(TIPS)` appears, on the host or a client; one traced sale moved the wallet by exactly the `Task Result` amount (`money.md`, probe). For the register, whether a tip is folded into `TotalMoney` is still open.
- **The pump tip is fixed, not rolled, and it is inside `TotalMoney`** (exe, "Pump tip" below). A player's fill that ends within 0.25 L of the target tips 10% of the fuel money (20% for a VIP customer). `FinishFuelMiniGame` adds the tip to the money it passes to `OnFinishedTask`, adds `TIP_TIMES` +1 to the local player's StatKeeper and the tip to the TIPS chart bucket, all by direct C++ calls that no UFunction hook sees.
- **No Blueprint calls `CalculateHappyAngry` or `CheckIsDirty`**, and nothing in any trace does either. `CalculateHappyAngry` returns `ETaskResult` (`UHTHeaderDump/GSS2/Public/AICharacterBase.h:508`), so it is the native happy/angry roll for a visit *(hypothesis: employee-served, with `HappyPercentChance` / `AngryPercentChance`)*.

## Classes

| Class | Kind | Role |
|---|---|---|
| `AGSSGameState` (`GSSGameState_BP_AiManger_C`) | native | `UpdateHappyAngry(Count, Instaginator, SourceOfRenown, HappyReason)` returns int32 (`GSS2.hpp:7089`, `UHT GSSGameState.h:734`). Delegates `OnHappyAngryUpdated(HappyCount, HappyMin, HappyMax, bIsHappy, CurrentPopularityLevel, Instaginator, Reason)` (0x0B10, `GSS2.hpp:7042-7043`) and `OnHappyAngryPopularityLevelUp` (0x0B20). `DTHappyAngryThreshold` (0x378). Legacy `HappyAmount` / `PopularityLevel` stay 0 and 1 |
| `URenownSubsystem`, `URenownPopularity` | native | `RenownSubsystem.RenownPopularity` (0x50) holds `RenownProgress` (0x60) and `RenownLevel` (0x78); `URenownPopularity.DTHappyAngryThreshold` (`GSS2.hpp:17856`). Rows are `FHappyAngryThreshold{HappyThreshold}` (`GSS2.hpp:1204`) |
| `AAICharacterBase`, `AIHumanBase_BP_C` | native, BP | `OnFinishedTask(FinishedTaskClass, RenownReason, TaskResult, TotalMoney, Instaginator)` (BP event fired natively, `GSS2.hpp:4464`), then `Task Result`, which calls `UpdateHappyAngry`. Mood fields: `CleanLevel` (`FCleanLevel{AlreadyChecked, TotalDecalsHit, DecalsToSpread, LimitAngry}`, 0x718), `TotalHappy` (0x77C), `TotalAngry` (0x780). Natives `UpdateCharacterDirtyStatus(DirtyCount)` returns bool (`GSS2.hpp:4447`), `CheckIsDirty()` returns bool, `CalculateHappyAngry()` returns `ETaskResult`, BlueprintPure (`GSS2.hpp:4500-4502`) |
| `GoToCash_C`, `TakeFuel_C`, `TakeToilet_C` | BP tasks | `OnTaskSuccess` / `OnTaskFailure` broadcast `AICharacterBase.OnStartActionAnim` and `OnStartDialogAnim` (`bytecode/GoToCash_C.txt:4-34`): the happy or angry line |
| `WBP_3D_Dialog_C` | BP widget | The text bubble and voice over a customer. `OnCharacterDialogStart(AiCharacterBase, DialogID)` is bound to `AICharacterBase.OnStartDialogAnim`; it reads `Dialogue3DStruct` (`MaleDialog`, `FemaleDialog`, sounds) and calls `PlayDialogue` |
| `TestScalingWidget_C` (`/Game/UI/UI_Brushes/Employee/TestScalingWidget`) | BP widget | **The mood face over one customer** (`AICharacterBase.Test3DWidget`, `AICharREF`). `UpdateHappy` (same seven parameters as `OnHappyAngryUpdated`, `TestScalingWidget.hpp:23`) is bound to `GSSGameState.OnHappyAngryUpdated`, so every face in view hears every popularity change; the ubergraph picks an image (`IMG_HAPPY`, `IMG_AngryEmplo`, `IMG_Dirty`, `IMG_Waiting`) *(hypothesis: only when `Instaginator` is its `AICharREF`)*. `DisplayMissingProduct(ItemList, DisplayTime)` shows `IMG_PRODUCT`. `SetReactionIMG` is empty (3 bytes) |
| `Happy_Widget_C`, `WBP_Hud_Popularity_Anim_C`, `PC_Station_Renown_C` | BP widgets | HUD bar: `OnHappyAngryUpdated`, then `PlayPlusAnimation` or `PlayMinusAnimation`, then `UpdateHappyAngry(CurrentHappy, MinHappy, HappyMax, HappyLevel)` (`Happy_Widget.hpp:25-28`). The PC renown tab |
| `ACashShop`, `CashShop_BP_C` | native, BP | `UI_EndOfMinigameNotification(MoneyEarned, bIsStrike, TotalProducts, SuccessProducts, AverageTimePerProduct, TipMoney)`, BlueprintImplementableEvent called from native (`GSS2.hpp:5434`, `UHT CashShop.h:383`). `StrikeCounter` (0x780), the counters and `AverageTimes` are the inputs *(hypothesis)* |
| `AFuelStation`, `FuelStation_Bp_C` | native, BP | `FinishFuelMiniGame(SpentFuel, TargetFuel)` fires `OnExtraMoney(ExtraMoney)` (BlueprintImplementableEvent, `GSS2.hpp:6786`, `UHT FuelStation.h:71`). The BP event only shows a notification (`fuel.md`) |
| `MAIN_NOTIFICATION_C` | BP widget | The end-of-minigame popup. `TipAmmount` (`UTextBlock`, 0x2D8) and `SetTipAmmount` (`FText`, 0x2E0) (`MAIN_NOTIFICATION.hpp:21-22`). Constructed after a paid checkout or fill, not after a cancelled one |
| `NPC_MONEY_WIDGET_C` | BP widget | The "+$" popup, created inside `Task Result` with `SetMoney`, `TaskClass` and `EconomyDetailed` set (`SetFloatPropertyByName` and friends), then `AddToViewport`: a screen widget, not one over the customer. `SetReasonImage` picks the icon from `TaskClass` |
| `UMinigameTutorialWidget`, `MiniGames_Tutorial_C`, `UQuestTipWidget` | native, BP | Hints. `UMinigameTutorialWidget:IsTipButton(FKeyEvent)` (`GSS2.hpp:16404`), `MiniGames_Tutorial_C.TipButton`, `UQuestBase.QuestTip` / `TipDescriptionKeybinds` |
| `AGSSPlayerCharacter` | native | delegate `OnTipAction(bIsPressed)` (0x778), `TipAction_Pressed` / `TipAction_Released` (`GSS2.hpp:7266-7267`, `7385-7386`): an input action next to `QuestlineAction` and `EscapeAction`. No Blueprint binds it. It is the hint key, local UI, **nothing to sync** |
| `UTutorialManager` | native | `HappyAngry_Enabled` (0x30): popularity counts only after the tutorial step (`quests.md`) |
| `FEmployeeStatByLevelStruct` | struct | `HappyPercentChance` (+0xC), `AngryPercentChance` (+0x10), `ExtraMoneyMultipler` (`GSS2.hpp:964-968`) |
| Enums (`GSS2_enums.hpp`) | | `ERenown_Reasons` (:1880): `SHOP_CUSTOMER_SERVED` 0, `FUEL_CUSTOMER_SERVED` 1, `CARS_WASHED` 2, `GARAGE_CUSTOMER_SERVED` 3, `ICE_CREAM_CUSTOMERS_SERVED` 4, `TRASH` 5, `TOILET` 6, `CHALLENGES` 7, `HELPING_JOE` 8, `WAITED_TOO_LONG` 9, `PARTY_SPOT` 10, `BIKER` 11, `CHEATS` 12, `DIRTY` 13, `STEALING` 14, `OTHER` 15, `NO_RENOWN` 16, `TIME` 17, `SACRIFICE` 18, `CUSTOMER_DIED` 19, `PLAYER_LITTERING` 20, `SHOWER` 21, `BUILDING_BOUGHT` 22, `LANDMARK_BOUGHT` 23, `LOTTERY` 24. `EEconomyDetailedYieldType::TIPS` = 17 (:634). `EGSS_Stat::TIP_TIMES` = 2, `HAPPY_EARNED` = 11 (:744) |

There is no complaint class, no review or rating, and no per-customer satisfaction value that lasts beyond one call. The closest are `FCleanLevel` (dirt a customer walked through) and `TotalHappy` / `TotalAngry`, which nothing in Blueprint writes (no bytecode file touches them), so they are native counters, kept for workers (`workers.md`).

## State

| Where (`Class.Field`) | Type | Meaning | Changes when |
|---|---|---|---|
| `URenownPopularity.RenownProgress` (0x60), `RenownLevel` (0x78) | int32 | Station popularity and its level | `UpdateHappyAngry`; native callers that skip the UFunction (fuel stations closing, below) |
| `AAICharacterBase.CleanLevel` (0x718) | `FCleanLevel` | Dirt hits on this customer and its anger limit | `UpdateCharacterDirtyStatus` (trash, bin, manhole overlaps), native decal overlaps *(hypothesis)*; the AI ubergraph reads `TotalDecalsHit` |
| `AAICharacterBase.TotalHappy` (0x77C), `TotalAngry` (0x780) | int32 | Happy and angry visits served by this worker | native; mirrored on worker pawns already (`worker stats` row) |
| `UTutorialManager.HappyAngry_Enabled` | bool | Whether popularity counts yet | tutorial step |
| `MAIN_NOTIFICATION_C.SetTipAmmount`, `TestScalingWidget_C` images, `WBP_3D_Dialog_C` text | widget state | What a player sees | per call, local |

Tips have no state: the amount lives only in the call arguments.

## Flow

### Paid register checkout (`register-checkout-params.log`, 15.932)

1. Native `ACashShop` ends the minigame and calls `CashShop_BP_C:UI_EndOfMinigameNotification` (S, parameters not logged). It creates `MAIN_NOTIFICATION_C` (`Construct`), then `GSSFunctionLibrary:GetStatKeeper`, `StatKeeper:AddValue` (stat unknown; `TIP_TIMES` is a candidate *(hypothesis)*).
2. The native then calls `AIHumanBase_BP_C:OnFinishedTask`, then `Task Result(GoToCash_C, SHOP_CUSTOMER_SERVED, TaskSuccess, money=12.32, Instaginator=None)`.
3. Inside `Task Result`: `AddMoney(PRODUCTS, 1, 12.32, ...)`, `NPC_MONEY_WIDGET_C`, `AddCashMoney(12.32)`, `StatKeeper:AddValue`, then **`GSSGameState:UpdateHappyAngry(Count=1, Instaginator=<the customer>, SHOP_CUSTOMER_SERVED, HappyReason=None)`**.
4. That fires `QuestChallengeManager:StatUpdated`, `Happy_Widget_C:OnHappyAngryUpdated`, `WBP_Hud_Popularity_Anim_C:PlayPlusAnimation`, `Happy_Widget_C:UpdateHappyAngry(CurrentHappy=46, MinHappy=15, HappyMax=50, HappyLevel=2)`, and `TestScalingWidget_C:UpdateHappy` on all three customer faces in view.
5. `GoToCash_C:FinishBeginTask`, `TaskBase:FinishBeginTask`, `CashShop:OnBeginFinishTaskAICharacter`, `GSS_Notification_Manager:CreateNotification` (side notification), `GoToCash_C:OnTaskSuccess`: action and dialog animations, `WBP_3D_Dialog_C:OnCharacterDialogStart`, `PlayDialogue`.

`Task Result`'s call list (`bytecode/AIHumanBase_BP_C.txt:61-97`) has no tip and no mood field: it scales by employee skill and VIP, pays, and calls `UpdateHappyAngry`.

### Cancelled checkout: the complaint (`customer-visit-angry.log`, 105.054)

`CashShop:CancelMinigame`, `UI_EndOfMinigameNotification` (no `MAIN_NOTIFICATION_C`, no `AddValue`), `OnFinishedTask`, `Task Result` (no `AddMoney`), `AddCashMoney`, **`UpdateHappyAngry`** (parameters not logged; a minus, `Count=-1` *(hypothesis)*), `PlayMinusAnimation`, `UpdateHappy` x3, `FinishBeginTask`, `CreateNotification`, then **`GoToCash_C:OnTaskFailure`**: `OnStartActionAnim_Event_0`, `NBM_Head_ABP_C:OnStartDialogAnim_Event_0`, `WBP_3D_Dialog_C:OnCharacterDialogStart`, `PlayDialogue` (the angry line). The customer then goes home (`GoToHome_C`). That is the whole "complaint".

### Paid fill with a bonus (`fuel-up-with-payment.log`, 6.901)

`FuelMiniGame_C:StopFuel`, `FuelStation:FinishFuelMiniGame` (N), which calls **`FuelStation_Bp_C:OnExtraMoney`** (S, creates `MAIN_NOTIFICATION_C`), then `QuestChallengeManager:StatUpdated` with no `StatKeeper:AddValue` UFunction above it (the native called `AddValue` directly, *hypothesis*), then `OnFinishedTask`, `Task Result`, `AddMoney`, `AddFuelMoney`, `AddValue`, `UpdateHappyAngry`, `Happy_Widget_C`, `PlayPlusAnimation`.

### Pump tip (exe, `AFuelStation::FinishFuelMiniGame` 0x141324880)

Read from the shipping exe (Steam build 22000268, preferred base 0x140000000). Arguments: `SpentFuel` (xmm1), `TargetFuel` (xmm2).

1. `GetCurrentUser` (0x1413ff550: `Waypoints[0]`, the customer at the pump) and the employee slot (0x1413ff540: `EmployeeeWayPoint` at 0x3C0). The fuel money is `SpentFuel * price`, the price from the game state for `FuelType` (0x578) (call 0x1413ac810).
2. **Employee at the pump:** the task result comes from the employee (0x141357330) and the money is the fuel money. No tip, no `TIP_TIMES`.
3. **Player fill** (the first player controller's pawn, checked to be an `AGSSPlayerCharacter`): the result is `TaskSuccess` when `SpentFuel` is within `TargetFuel * (1 +- SuccessTolerance)` (0x57C), which also adds 1 to `GSSGameState.FuelStrike` (0xA28); otherwise `TaskFalse` and the strike goes to 0.
4. **The tip** (0x141324a87 to 0x141324b69), only when `|TargetFuel - SpentFuel| < 0.25` (constant at 0x14401ce64), whatever the result: `NumberOfFuelRecords` (0xA30) += 1; `tip = 0.1 * fuel money` (constant at 0x14401ce60), doubled when the customer's `AICharacterInfoStruct.SpecialCharacterType` (0x6A8) is `VIP`; `OnExtraMoney(tip)` (the popup); `EconomyTrackingSubsystem:AddNewDailyEconomyInfo(tip, 1, TIPS)` (0x141529790); **money += tip**; `StatKeeper:AddValue(TIP_TIMES, 1)` on the player character's `StatKeeper` (0x8E8), a direct call to 0x1414e8ae0. No random number is drawn anywhere in the function.
5. `FuelLast` (0xA2C) = `|TargetFuel - SpentFuel|`, and the player's `EconomyTracker` (0x8F0) adds the litres and the price.
6. With a customer: its `OnCharacterMiniGameFinished` (0x5B8, which runs `OnFinishedTask`) is broadcast with the task class, the task's renown reason, the result, **the money including the tip** and the player as `Instaginator`; then the task is finished (0x1416e2f10) and `AddNewDailyEconomyInfo(fuel money, litres, GAS)`.

So the traced `OnExtraMoney` at 6.901 (`fuel-up-with-payment.log`) is this tip, and the lone `QuestChallengeManager:StatUpdated` after it is the `TIP_TIMES` add's delegate.

### Other popularity sources

| Source | How | Seen |
|---|---|---|
| Toilet | `Task Result(TakeToilet_C, TOILET, TaskSuccess, ...)`, `UpdateHappyAngry(Count=1, <customer>, TOILET)` | `host-station-open.log` 65.404 |
| Closing the pumps (fuel price change) | `FuelPriceBoard:OpenCloseAllFuelStations(bOpen=False)` sends queued customers home and drops popularity by 1 each with **no `GSSGameState:UpdateHappyAngry` UFunction call**: only `Happy_Widget_C:OnHappyAngryUpdated` shows (44, then 43) | `fuel-price-board-apply-reset.log` 10.967 |
| `AIHumanBase_BP_C` ubergraph | calls `UpdateHappyAngry` outside `Task Result`; it also handles `ReceiveAnyDamage`, `CannonBallHit`, `GoToHome` *(which one, hypothesis)* | bytecode only |
| `PlayerCharacter_BP_C` ubergraph | calls `UpdateHappyAngry` (`PLAYER_LITTERING` *(hypothesis)*) | bytecode only |
| `WBP_MagazineThief_C` ubergraph | thief (`STEALING` *(hypothesis)*); the event is blocked on clients | bytecode only |
| `PC_Station_Renown_C` ubergraph | probably a 0 refresh when the tab opens *(hypothesis)* | bytecode only |
| `GSSPlayerController_BP_C` ubergraph, `Cheat_AddHappyAngry` | cheats | bytecode only |
| Dirt and trash on customers | `00_TrashItem_C`, `TrashBinSmall_BP_C`, `SewerManhole_01_BP_C` ubergraphs call `AICharacterBase:UpdateCharacterDirtyStatus` (from their `BndEvt__...BeginOverlap` handlers and `00_TrashItem_C:OnAiCharacterOverlap`). Whether that reaches popularity natively (`DIRTY`, `TRASH`) is not traced | bytecode only |
| Waiting too long | `WAITED_TOO_LONG` and `IMG_Waiting` exist, but no customer gave up in 4 min 45 s (`customers.md`) | not seen |

## Hook points

| Function | Pre/Post | Use |
|---|---|---|
| `RenownPopularity.RenownProgress`, `RenownLevel` (field mirror) | poll | **Shipped:** host's values to clients every second; the client then calls `GSSGameState:UpdateHappyAngry` with default arguments (Count 0) to redraw the HUD |
| `AIHumanBase_BP_C:Task Result` | block (client, replicas) | **Shipped** (`RemoteCheckout`): the visit's popularity runs once, on the host, when it settles `CheckoutResult` |
| `GSSGameState:UpdateHappyAngry` (N) | post (host) | **Planned:** when `Instaginator` is a shared customer, send its net id and the sign so clients can show the face on the replica |
| `GSSGameState:UpdateHappyAngry` (N) | post (client) | **Planned:** detect local changes (`Count != 0`, outside the mirror's own refresh). Natives called from bytecode can't be blocked (ADR 0002), and the pump closing skips the UFunction, so blocking is not an option |
| `TestScalingWidget_C:UpdateHappy` | call (client) | **Planned:** on the replica's `Test3DWidget` object, with the replica as `Instaginator` |
| `WBP_3D_Dialog_C:OnCharacterDialogStart` | call (client) | **Being added** (`WalkerReplicas::show_dialog`, on the pawn's `Dialog3D` widget, after the head anim call): the bubble and voice on replicas |
| `AIHumanBase_BP_C:CustomerProductNotFound` | forwarded call (host to client) | **Being added:** call row with the new `Target::Customers`, so `TestScalingWidget_C:DisplayMissingProduct` shows on replicas |
| `00_TrashItem_C:OnAiCharacterOverlap`, `00_TrashItem_C:BndEvt__SphereOverlap_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature`, `TrashBinSmall_BP_C:BndEvt__Box_0_K2Node_ComponentBoundEvent_2_ComponentBeginOverlapSignature__DelegateSignature`, `SewerManhole_01_BP_C:BndEvt__Box_0_K2Node_ComponentBoundEvent_2_ComponentBeginOverlapSignature__DelegateSignature` | block (client, when the other actor is a replica) | The Blueprint callers of `UpdateCharacterDirtyStatus`. `maintenance.md` plans to block `UpdateCharacterDirtyStatus` / `CheckIsDirty` themselves, but they are natives (one called from bytecode, one from nothing) and **neither is in `ClientAuthority`'s `k_rules`** (`game/customers/ClientAuthority.cpp:24-52`) |
| `GSSGameState_BP_C:OnHappyAngryPopularityLevelUp_Event_0` | block (client) | **Shipped** (`ClientAuthority`): a level reached on a client must not run the rewards there. The cutscene is played separately (`quests.md`) |
| `CashShop_BP_C:UI_EndOfMinigameNotification` | none | Local popup for the player who served. Already right: the serving machine runs its own minigame |
| `FuelStation_Bp_C:OnExtraMoney` | post (all), call (others) | **Shipped** (`FuelTips`): the tip popup is sent as `FuelTip` and replayed on every other screen (below) |
| `AICharacterBase:CalculateHappyAngry` | none | Native, no Blueprint caller; employees run only on the host (`WorkerFreeze`) |
| `GSSPlayerCharacter:TipAction_Pressed`, `OnTipAction` | none | Hint key |

## Authority plan

| Decision / change | Who decides | Clients do |
|---|---|---|
| Popularity value and level | **host** | Mirror (shipped). Planned: put back the host's value right after any local change, and never run level-up rewards |
| Visit outcome (happy or angry) and its popularity point | **host** for host customers; a client serving one decides the minigame result and sends `CheckoutResult`, the host applies it (shipped) | Skip `Task Result` on replicas (shipped) |
| Tip amount | **the serving machine's native minigame**; the host only caps the total (`k_max_checkout_money`, `fuel_pay_limit`, `core/sync/FuelTankSync.cpp:13-15`) | Nothing new. The pump's tip is a fixed rule on the fill (no roll, so nothing for `rng.md`) and is inside the money `CheckoutResult` carries; at most 20% over the fuel money, well under the cap (2 x litres x price + 25). If a register tip is paid outside `TotalMoney`, the wallet watcher catches it as `MoneyDelta`, so it is still paid once |
| Tip stats (`TIP_TIMES`) | the serving player's own StatKeeper; **host** for challenges | A register tip's `AddValue` runs in `CashShop_BP_C`'s ubergraph and reaches the host as `StatAdded`. A pump tip's is a direct C++ call in the client's own `FinishFuelMiniGame`; the client reads its counts around that call and sends the rise as `StatAdded` (shipped) |
| The TIPS chart bucket (and the GAS entry) of a client's fill | **host** | Not synced: the client's `FinishFuelMiniGame` adds both to its own chart, which `ChartShare` overwrites with the host's, and the host's settle (`OnFinishedTask`) adds neither |
| Mood face over a customer | **host** (it ran `UpdateHappyAngry`) | Planned: show it on the replica from a host message |
| Complaint line and bubble | **host** (the task's `OnTaskFailure`) | Head animation shipped (`CustomerAnim`); bubble and voice through `WBP_3D_Dialog_C` being added |
| Dirt and trash anger on customers | **host** | Planned: skip the overlaps on replicas |
| Popularity from a client's own acts (littering, hurting a customer) | **host** | Planned: send the change as an action; the host calls `UpdateHappyAngry` with the same count and reason |
| Employee-served moods (`CalculateHappyAngry`), `TotalHappy`, `TotalAngry` | **host** | `worker stats` mirror row (shipped) |

### What already syncs

- Popularity value and level: field mirror row `popularity` (`MirrorTables.cpp:13-17`), with the HUD refresh. Protocol 25, on with `CopyHostValues`.
- Visit outcome, money (tip included if it is in `TotalMoney`) and the popularity point for client-served customers: `CheckoutResult` (`core/protocol/CustomerMessages.h:197-214`), settled by `CheckoutHost` with `OnFinishedTask` (`game/shop/checkout/CheckoutHost.cpp:192-198`).
- The tip popup for the player who served: their own minigame shows it.
- Stats from `CashShop_BP_C`'s `AddValue`: `StatsShare` (`stats.md`).
- A client's pump tip `TIP_TIMES` on the host's challenges: `StatsShare` (below).
- The angry head animation on replicas: `CustomerAnim`. The bubble and voice (`WalkerReplicas::show_dialog`) and the missing-product icon (`CustomerProductNotFound` call row on `Target::Customers`), protocol 33.
- Worker `TotalHappy` / `TotalAngry`.

### Implemented: faces and the host's popularity (protocol 33)

- **Mood face (`game/customers/CustomerMoods`):** the host post-hooks `TestScalingWidget_C:UpdateHappy` and keeps only the call whose `Instaginator` is the face's own `AICharREF` and a shared customer, then sends its arguments as `CustomerMood`. The client calls `UpdateHappy` on the replica's `Test3DWidget` with the replica as the instigator, setting `AICharREF` first if the face has none.
- **Drift (`FieldMirror`, `core/sync/FieldSync`):** a client keeps the host's latest text of every mirrored field and checks it once a second; a field its own game changed is written back and the row's update function runs. This covers changes with no hookable call, such as the pump closing. Applies to every field row, since the host owns all of them.
- **Skipped on clients (`ClientAuthority`):** `00_TrashItem_C:OnAiCharacterOverlap`, the `TrashBinSmall_BP_C` and `SewerManhole_01_BP_C` box overlaps when the other actor is an `AICharacterBase`, and `GSSGameState_BP_C:OnHappyAngryPopularityLevelUp_Event_0`. A rule can now name an actor parameter, and is then skipped only for customers and workers.

### Implemented: client-caused popularity, the "+$" popup, the HUD sign (protocol 36)

- **Client-caused popularity (`game/economy/PopularityShare`, `core/sync/PopularitySync`):** a client post-hooks `GSSGameState:UpdateHappyAngry`. A call with a non-zero `Count` and `SourceOfRenown` `PLAYER_LITTERING` (20) or `CUSTOMER_DIED` (19) is sent to the host as action 160; any other reason is the host's already (customer visits, dirt, events) and only logged. The host calls `UpdateHappyAngry` with the same count and reason and no instigator, and the mirror brings the new value back. *Hypothesis:* that littering and a client hitting a customer reach `UpdateHappyAngry` with those reasons (trace C).
- **HUD sign:** clients pre-hook `Happy_Widget_C:OnHappyAngryUpdated` and set `bIsHappy` from the change in (`CurrentPopularityLevel`, `HappyCount`) since its last call, so the mirror's Count 0 redraw plays the animation that matches. Unchanged values leave the game's own choice.
- **Level-up cutscene (`game/economy/LevelUpCutscene`, `core/sync/PopularitySync` `LevelUpWatch`):** the mirror writes the host's level without firing `OnHappyAngryPopularityLevelUp`, so clients play it themselves (`quests.md`, "Popularity level-up").
- **"+$" popup (`game/economy/MoneyPopups`):** the host post-hooks `NPC_MONEY_WIDGET_C:Construct` and sends `SetMoney`, the `TaskClass` path and `EconomyDetailed` as `MoneyPopup`. A client makes the widget (`WidgetBlueprintLibrary:Create` with its own controller), sets the three fields and calls `AddToViewport`, which runs `Construct` as the game's own Create node does. Every payment the host's game pops up shows on every client, not only the one who served.

### Implemented: pump tip stats (no wire change)

- **Client (`game/economy/StatsShare`, `core/sync/NativeStatWatch`):** pre and post hooks on `/Script/GSS2.FuelStation:FinishFuelMiniGame` (a native called from `FuelMiniGame_C:StopFuel`'s bytecode; UE4SS swaps its `Func`, as for `CarLift:FinishCarLiftGame`). Before it the local player's `StatKeeper.Stats` are read, after it read again; every personal stat that rose by more than the `AddValue` hook saw on that StatKeeper meanwhile is sent as `StatAdded` (252) on the next tick. Station stats (`MONEY_EARNED`, `HAPPY_EARNED`, `POPULARITY_LEVEL`, the `DAYS_SINCE_*` two) are left out. In practice that is `TIP_TIMES` +1 for a fill within 0.25 L. Log (info): `[GSSCoop/stats] this player's fill added TIP_TIMES +1.00 natively; sending it to the host`.
- **Host:** unchanged. `StatAdded` is applied held (`player_stats::add_held`), so `QuestChallengeManager:StatUpdated` counts the tip and the host's own `TIP_TIMES` stays where it was. Log (verbose): `[GSSCoop/stats] player 2 TIP_TIMES +1.00; the host's own count is kept`.
- **Counted once:** the client's profile has it from its own native call, the host's challenges from `StatAdded`. The host never runs `FinishFuelMiniGame` for a client's fill (`CheckoutHost` calls `OnFinishedTask` directly), so the host's game adds no `TIP_TIMES` of its own, and `StatCredit` for that fill carries only `FUEL_CUSTOMER_SERVED`.
- **Money:** nothing new. The tip is in the `money` of `CheckoutResult` (from `Task Result`'s `money`), which the host pays.
- **Not covered:** the TIPS and GAS chart entries of a client's fill (Authority plan). A fill the mod ends itself (`stop_fill` in `StationUse`, when the host settles the customer first) still sends its tip stat if it landed within 0.25 L, as the client's game counted it.
- **Unverified in game:** that the hook fires for the widget's bytecode call; that a VIP replica keeps `SpecialCharacterType` (only the tip size depends on it).

### Implemented: tip popup for everyone

- **What `OnExtraMoney` does** (`FuelStation_Bp`, exported with `tools/AssetExport` and `bp2txt.py`): the event stores `ExtraMoney` and jumps to ubergraph offset 3947, which runs `WidgetBlueprintLibrary:Create(self, MAIN_NOTIFICATION_C, None)`, `Conv_FloatToText(ExtraMoney)` into `SetTipAmmount`, `Set_Icon` = `Exclemation_Mark_Small_ICO`, `AddToViewport(0)`, and ends. `MAIN_NOTIFICATION_C`'s `Construct` only sets visibility, the text, plays `CustomerTip_Cue` and an animation, then removes itself after a delay. No money, stat, chart or popularity call anywhere, so calling the event is safe.
- **Sender (`game/shop/FuelTips`, `core/sync/FuelTipSync`):** every machine post-hooks `FuelStation_Bp_C:OnExtraMoney`. Native `FinishFuelMiniGame` fires it only for the local player's own fill, so a call that is not the mod's own replay is this player's tip. It goes out as `FuelTip` (68) `{sender, station, amount}` with the pump's entity id; a client sends it to the host, the host to every client. Log (info): `[GSSCoop/fuel] this player got a $1.20 tip at pump 31; sending it to the others`.
- **Relay:** the host takes the earner from the connection, not the sender field, shows the tip and passes it on to every player but the earner with `sender` set.
- **Show:** the receiver calls `OnExtraMoney(amount)` on its own copy of that pump on the next frame, inside `TipQueue::replay()`, so its own hook does not send it back. Log (info): `[GSSCoop/fuel] player 2 got a $1.20 tip at pump 31; shown here`.
- **Checks:** `amount` finite, above 0 and below 100000; a pump with no shared id is not sent (one warning). At most 8 queued each way.
- **Setting:** `ShareCustomers`, like the "+$" popup.
- **Unverified in game:** that the post hook sees the native's `ProcessEvent` call to the Blueprint event, and that the popup looks right when two tips land together.

### Double-popularity risk (before protocol 33)

Replicas are full `AIHumanBase_BP_C` pawns with collision on (`WalkerReplicas.cpp:33`), and `AIHumanBase_BP_C:ReceiveTick` is not blocked. So on a client, trash, small bins, manholes and maybe stains can reach `UpdateCharacterDirtyStatus` on a replica, and a client player can hurt one. Any popularity change these make is local: nothing reports popularity to the host. The mirror only writes when the host's value changes, so the client's bar stays off by those points until the host's next change, and a client can count the same dirt event the host already counted. If a local change crosses a level, the client may run `OnHappyAngryPopularityLevelUp` (stream levels, rewards) on its own. The value the host keeps is never doubled; the client's view and its level-up handler are.

## Gaps for the sync card

For "Satisfaction, tips and complaints":

1. **Mood face on replicas (P1).** Host: post-hook `GSSGameState:UpdateHappyAngry`; when `Instaginator` is a customer in `CustomerShare`, send `{customer, happy (bool), reason (u8)}`. Client: call `TestScalingWidget_C:UpdateHappy` on the replica's `Test3DWidget` with the replica as `Instaginator` and the mirrored popularity values, not `UpdateHappyAngry` (that would change the value). The new `Target::Customers` call row forwards functions on the customer pawn; this one is on a widget and keyed by an object argument, so it needs either a small message or call forwarding that maps an object argument to the replica. Check first that the widget filters on `AICharREF`.
2. **Complaint bubble and voice on replicas.** Being done in the working tree (`WalkerReplicas::show_dialog`, protocol 33). Left for this card: check D in game.
3. **Client-local popularity changes (P1).** Client post-hook on `UpdateHappyAngry` (skip the mirror's Count 0 refresh): log it, and have the field mirror write the last host value back at once. Make this a generic mirror option ("host value is final") rather than a popularity special case, since the pump closing changes popularity without the UFunction.
4. **Skip dirt overlaps on replicas (P1).** Block, on clients and only when the other actor is a replica: `00_TrashItem_C:OnAiCharacterOverlap`, `TrashBinSmall_BP_C:BndEvt__Box_0_K2Node_ComponentBoundEvent_2_ComponentBeginOverlapSignature__DelegateSignature`, `SewerManhole_01_BP_C:BndEvt__Box_0_K2Node_ComponentBoundEvent_2_ComponentBeginOverlapSignature__DelegateSignature`. Then drop the `UpdateCharacterDirtyStatus` / `CheckIsDirty` block from `maintenance.md`'s plan (natives, not blockable that way). Coordinate with the litter card.
5. **Block the level-up rewards on clients (P1).** Add `GSSGameState_BP_C:OnHappyAngryPopularityLevelUp_Event_0` to `ClientAuthority` (`quests.md` plan), once trace E shows whether the mirror's refresh can trigger it.
6. **Client-caused popularity (P2, done in protocol 36; check with trace C).** For changes on a client whose cause exists only there (`PLAYER_LITTERING`, `CUSTOMER_DIED` from a client hit), send a "popularity change" action `{count, reason}`; the host calls `UpdateHappyAngry` with a null instigator. Needs trace C to list which sources happen.
7. **Tip stats (P2, pump part done).** The pump's tip is inside `TotalMoney` and its `TIP_TIMES` is a native add on the filling machine (exe), so the client now forwards it as `StatAdded` ("Implemented: pump tip stats"); `CheckoutResult` needed no tip field. Left: the TIPS and GAS chart entries of a client's fill (known gap), and the register side once trace A shows whether its tip is in `TotalMoney`.
8. **"+$" on clients (P2, done in protocol 36: it is a screen popup, not one over the customer).** The client who served sees its own `MAIN_NOTIFICATION_C` but not `NPC_MONEY_WIDGET_C`, which only the host creates (inside `Task Result`). Cosmetic; could ride on `CustomerMood`.
9. **HUD animation sign on clients (P2, done in protocol 36 by setting `bIsHappy` from the values).** Check whether the Count 0 refresh plays the plus or minus animation; if it is always one, send the sign with the mirror refresh.

## Open questions / next traces

- [ ] Is the register's tip inside `OnFinishedTask.TotalMoney`, and how big is it? (trace A)
- [x] Pump: the tip is inside `TotalMoney`, 10% of the fuel money (20% for a VIP) for a fill within 0.25 L, and `FinishFuelMiniGame` adds `TIP_TIMES` +1 natively (exe, "Pump tip"); trace A step 5 would confirm it in game.
- [x] Which stat does `CashShop_BP_C`'s `AddValue` add? `TIP_TIMES` +1 on a strike under 3 s per product (`stats.md`, bytecode).
- [ ] `Count` for an angry visit, and `HappyReason` values. (trace A)
- [ ] Do dirt, trash and stains change popularity, through which call, and does the face show `IMG_Dirty`? (trace B)
- [ ] What changes popularity on a client in a session, and does the HUD refresh play the right animation? (trace C)
- [ ] Does a replica show the complaint bubble with `show_dialog`? (check D)
- [ ] Can a mirrored write or Count 0 refresh fire `OnHappyAngryPopularityLevelUp` on a client? (trace E)
- [ ] Does `TestScalingWidget_C:UpdateHappy` filter on `AICharREF`? (trace A: the three faces in view should change only one image)
- [x] Is there a complaint system? No: the angry dialog from `OnTaskFailure` plus the popularity point.
- [x] Where are tips computed? Natively in `ACashShop` and `AFuelStation`, passed to `UI_EndOfMinigameNotification(TipMoney)` and `OnExtraMoney(ExtraMoney)`; not in `Task Result`.
- [x] `GSSPlayerCharacter:TipAction_Pressed` (`OnTipAction`): the hint key, not tipping.

### Trace requests for Joel

GSSTracer reads its INI once at start, so edit `[Params] Functions` before launching. Note the popularity number on the HUD before each step.

**Trace A: tips and moods** (single player, `research/traces/YYYY-MM-DD_tips-and-moods.log`)
1. Level 2 save or later, station open, register and one pump working. Note the wallet. F2 to start.
2. Register: serve one customer as fast and cleanly as you can (aim for a strike). Note the popup's tip and the wallet.
3. Serve a second one slowly, with a few failed scans. Note the popup and the wallet.
4. Start a third checkout and walk away from the register so the customer leaves angry.
5. Pump: fill one car exactly to its target, then fill another and overshoot with turbo. Note each popup and the wallet. Expected from the exe: the exact fill shows a tip of 10% of the fuel money (20% for a VIP), `OnFinishedTask.TotalMoney` is fuel money plus tip, and one `StatUpdated(TIP_TIMES)` has no `AddValue` above it; the overshoot has no `OnExtraMoney`.
6. F2 to stop.
- `[Params] Functions`: `:UI_EndOfMinigameNotification;:OnExtraMoney;:FinishFuelMiniGame;:OnFinishedTask;Task Result;:AddMoney;:AddValue;:StatUpdated;:UpdateHappyAngry;:OnHappyAngryUpdated;:UpdateHappy;:AddCashMoney;:AddFuelMoney;:OnCharacterDialogStart`
- Answers: tip sizes, whether `TotalMoney` includes them, which stats are added (`TIP_TIMES`?), the angry `Count`, and which face widget reacts.

**Trace B: dirt and trash on customers** (single player, `research/traces/YYYY-MM-DD_customer-dirty-mood.log`)
1. Drop five or six trash items on the path to the shop door, and leave any stains there. F2 to start.
2. Stand near the door and watch three customers walk through. Note what face appears over them.
3. F2 to stop.
- `[Params] Functions`: `:UpdateCharacterDirtyStatus;:CheckIsDirty;:OnAiCharacterOverlap;:UpdateHappyAngry;:UpdateHappy;:SpawnDirtyActorByCustomer;:GoToHome`
- Answers: whether dirt costs popularity, through which call (`DIRTY` / `TRASH`), and whether it can be caught on a client.

**Trace C: popularity on a client** (two instances; `research/traces/YYYY-MM-DD_client-popularity.log` from the client, plus both GSSCoop logs)
1. Host a session, client joins. F2 on the client.
2. Client: drop trash where host customers walk and wait for two to cross it. Then drop a can on the ground and leave it (littering). Then throw an item at a customer.
3. Host: serve one register customer and cancel one checkout while the client watches.
4. F2, note both HUD numbers, leave.
- `[Params] Functions` (client): `:UpdateHappyAngry;:OnHappyAngryUpdated;:UpdateHappy;:UpdateCharacterDirtyStatus;:ReceiveAnyDamage;:OnCharacterDialogStart;:OnStartDialogAnim_Event_0;:PlayPlusAnimation;:PlayMinusAnimation`
- Answers: which local calls change the client's popularity, how long until the host's value returns, whether replicas show the face and the bubble, and which HUD animation the refresh plays.

**Check D: complaint bubble on a replica** (two instances, no trace, needs the protocol 33 build). Host starts a checkout and walks away; the client stands next to the customer. Does the client see the angry text bubble and hear the line? Same with the client serving and cancelling.

**Trace E: level-up on a client** (two instances, client trace `research/traces/YYYY-MM-DD_client-popularity-level.log`). Host save one or two points below a popularity level. F2 on the client, host serves customers until the level goes up, F2.
- `[Params] Functions` (client): `:UpdateHappyAngry;:OnHappyAngryPopularityLevelUp_Event_0;:HappyAngryPopularityLevelUp;:LoadStreamLevel;:AddEventDisplay`
- Answers: whether the client runs the level-up rewards when it copies the host's level.

## Sources

- Traces (`research/traces/`): `2026-12-01_register-checkout-params.log` (15.932, lines ~1272-1320), `2026-12-01_customer-visit-angry.log` (105.054, lines ~1479-1510), `2026-12-01_fuel-up-with-payment.log` (6.901, lines ~249-281), `2026-12-03_host-station-open.log` (65.404, lines ~355-388), `2026-12-02_fuel-price-board-apply-reset.log` (10.967, lines 394-441)
- Headers (`research/dumps/build-22000268-full/CXXHeaderDump/`):
  - `GSS2.hpp`: `FCleanLevel` (:532), `FEmployeeStatByLevelStruct` (:964), `FGameStatus` (:1149), `FHappyAngryThreshold` (:1204), `FSavedAICharacters.TotalHappy` (:2457), `AAICharacterBase` (:4393-4502), `ACashShop` (:5324-5434), `AFuelStation:OnExtraMoney` (:6786), `AGSSGameState` (:6890, :7042-7089), `AGSSPlayerCharacter.OnTipAction` (:7266), `TipAction_Pressed` (:7386), `ALotteryMachine.HappyAngryMultiplier` (:9082), `UMinigameTutorialWidget:IsTipButton` (:16404), `URenownPopularity` (:17856), `UTutorialManager` (:19404)
  - `GSS2_enums.hpp`: `EEconomyDetailedYieldType` (:634), `EGSS_Stat` (:744), `ERenown_Reasons` (:1880)
  - BP: `FuelMiniGame.hpp`, `MAIN_NOTIFICATION.hpp`, `CashShop_BP.hpp`, `TestScalingWidget.hpp`, `Happy_Widget.hpp`, `AIHumanBase_BP.hpp`, `FuelStation_Bp.hpp`
- UHT (`UHTHeaderDump/GSS2/Public/`): `AICharacterBase.h` (:341, :502, :508), `GSSGameState.h` (:734), `CashShop.h` (:383), `FuelStation.h` (:71)
- Bytecode (`bytecode/`): `AIHumanBase_BP_C`, `GoToCash_C`, `CashShop_BP_C`, `FuelStation_Bp_C`, `FuelMiniGame_C`, `MAIN_NOTIFICATION_C`, `TestScalingWidget_C`, `Happy_Widget_C`, `PC_Station_Renown_C`, `WBP_3D_Dialog_C`, `PlayerCharacter_BP_C`, `GSSPlayerController_BP_C`, `WBP_MagazineThief_C`, `00_TrashItem_C`, `TrashBinSmall_BP_C`, `SewerManhole_01_BP_C`
- Code: `mod/GSSCoop/src/game/mirror/MirrorTables.cpp`, `game/customers/ClientAuthority.cpp`, `game/customers/replicas/WalkerReplicas.cpp`, `game/shop/checkout/RemoteCheckout.cpp`, `CheckoutHost.cpp`, `CheckoutClient.cpp`, `core/protocol/CustomerMessages.h`, `core/sync/FuelTankSync.cpp`
- Related docs: `money.md`, `customers.md`, `shop.md`, `fuel.md`, `maintenance.md`, `stats.md`, `quests.md`, `workers.md`, `rng.md`
