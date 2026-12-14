# In-game UI

> **Status:** done. All three features ship: the HUD overlay (`game/ui/hud/`), the pause guard (`game/ui/PauseGuard`) and the main menu buttons (`game/ui/MainMenuButtons`, `MenuWidgets`), with the co-op worlds and co-op keys screens. Checked in game on 2026-12-02 with `uispike.lua` (one instance, solo and hosting); text on the menu map is deferred. Text chat (`game/ui/chat/`, section 6) is written but not yet checked in game.
> **Sources:** dump build `research/dumps/build-22000268` (`CXXHeaderDump/GSS2.hpp`, `Engine.hpp`, `UMG.hpp`, `GSS_NewHUD_BP.hpp`, `MainMenuOverviewWidgetBP.hpp`, `MainMenuContainerWidgetBP.hpp`, `MainButton.hpp`, `InteractableUserWidget.hpp`, `InteractableMenuWidgetBP.hpp`, `IngameMenu*.hpp`, `WBP_SaveSlot.hpp`, `WBP_SaveScreen.hpp`, `BPC_PhotoMode.hpp`; parameter offsets from `UE4SS_ObjectDump.txt`), the player's `Input.ini`, `time.md`.

## Summary

Three UI features co-op needs: text on screen (player list, name tags, status), a pause menu that doesn't pause the world, and Host / Join buttons on the main menu.
This file has the class names, parameter layouts and the approach for each, all of which shipped. `mod/CoopProbe/Scripts/uispike.lua` checked them in game (see the end).

Parameter offsets are hex offsets into the ProcessEvent parameter block, from the `[o: ..]` field of the object dump. `FunctionCall` zeroes that block and never constructs or destroys it, which matters for the `FString` and `FText` notes below.

## 1. Text on the HUD

### Classes

| Class | Kind | Notes |
|---|---|---|
| `AHUD` (`/Script/Engine.HUD`) | engine | `PlayerOwner` 0x220, flags byte 0x228 (`bLostFocusPaused`, `bShowHUD`, `bShowDebugInfo` in that bit order), `Canvas` 0x270. Size 0x310 |
| `AGSS_NewHud` (`/Script/GSS2.GSS_NewHud`) | native | The game's HUD. Owns the HUD widgets: `PlayerOverlayRef` 0x448, `NotificationManagerRef` 0x460, `BaseWidgets` 0x490. `OnEscapeDown(bool)`, `ToggleHudWidgets(ESlateVisibility)` |
| `GSS_NewHUD_BP_C` (`/Game/NewUI/GSS_NewHUD_BP`) | BP | **Implements `ReceiveDrawHUD`** (`/Game/NewUI/GSS_NewHUD_BP.GSS_NewHUD_BP_C:ReceiveDrawHUD` exists in the object dump), plus `ReceiveBeginPlay` |

- **Game map:** the actor dump of DemoMapka has `GSS2GameMode_BP_C` and one `GSS_NewHUD_BP_C`.
- **Menu map:** not in the dumps. The menu uses a plain `PlayerController` (`findings.md`), so it probably has the engine's `AHUD` or none. The probe logs it.

### Functions

`ReceiveDrawHUD(int32 SizeX, int32 SizeY)` is a `BlueprintImplementableEvent`. `AHUD::PostRender` calls `DrawHUD` only while `bShowHUD` is set, and `DrawHUD` calls the event every frame. The canvas is only valid inside that call; draw calls made at any other time log a warning and do nothing.

| Function (`/Script/Engine.HUD:`) | Parameters (offset) | Block |
|---|---|---|
| `ReceiveDrawHUD` | `SizeX` int32 0x00, `SizeY` int32 0x04 | 0x08 |
| `DrawText` | `Text` FString 0x00, `TextColor` FLinearColor 0x10, `ScreenX` float 0x20, `ScreenY` float 0x24, `Font` UFont* 0x28, `Scale` float 0x30, `bScalePosition` bool 0x34 | 0x38 |
| `DrawRect` | `RectColor` FLinearColor 0x00, `ScreenX` 0x10, `ScreenY` 0x14, `ScreenW` 0x18, `ScreenH` 0x1C (floats) | 0x20 |
| `GetTextSize` | `Text` FString 0x00, `OutWidth` float 0x10 (out), `OutHeight` float 0x14 (out), `Font` UFont* 0x18, `Scale` float 0x20 | 0x28 |
| `Project` | `Location` FVector 0x00, `ReturnValue` FVector 0x0C | 0x18 |

- `DrawLine`, `DrawTexture`, `DrawTextureSimple` and `Deproject` also exist. The overlay uses `DrawLine` (edge marker chevrons), `DrawTexture` (icons, `BlendMode` 2 = translucent, tinted through `TintColor`) and `Deproject` (camera axes for markers of players behind you). Icons come from `KismetRenderingLibrary:ImportFileAsTexture2D` (`WorldContextObject` 0x00, `Filename` FString 0x08, `ReturnValue` UTexture2D* 0x18).
- `Project` returns screen pixels in X and Y. Z is 0 when the point is behind the camera, so skip the tag then.
- A null `Font` falls back to the engine's medium font (UE 4.27 `AHUD::DrawText`).

### Fonts (from the object dump)

| Path | Notes |
|---|---|
| `/Engine/EngineFonts/Roboto.Roboto` | Engine font, always loaded. Default choice |
| `/Engine/EngineFonts/RobotoDistanceField.RobotoDistanceField` | Engine font |
| `/MenuSystemPro/Fonts/Oswald-Regular_Font.Oswald-Regular_Font` | The menu's font, if we want to match the game's look |
| `/Game/PTSansNarrow-Regular_Font.PTSansNarrow-Regular_Font`, `/Game/Fonts/Anton-Regular_Font...` | Other game fonts |

### Approach

- **Hook:** in C++, a post observer on `GSS_NewHUD_BP_C:ReceiveDrawHUD` through `HookRegistry`, then draw from inside the callback. Shipped in `hud/Overlay` (with `hud/HudCanvas` for the draw calls). Text on the menu map would need the base `AHUD` event instead (see Deferred at the end).
- **FString parameters:** an `FString` is `{TCHAR* Data, int32 Num, int32 Max}`. Point `Data` at a null-terminated `wchar_t` buffer we own, with `Num = Max = length + 1`. The native thunk copies it into its own string, and since `FunctionCall` never destroys the block, the engine never frees our buffer. `FunctionCall::set_string` does this.
- **Name tags:** `Project(pawn location + Z offset)`, then `GetTextSize` to centre the text, then `DrawRect` behind it and `DrawText`.
- **Player list:** draw it while the hold key is down (see section 4). Shipped in `hud/PlayerList`; name tags in `hud/NameTags`.
- **Text sizes:** `GetTextSize` results are cached (`core::TextSizeCache`) and dropped when the scale or the window size changes, then refreshed 0.5 s later and at doubling gaps up to every 30 s. A size measured while the map was still loading could be wrong and stayed cached until the scale changed: the host's status bar drew "Hosting" over "2 players" at 1280x720 until a switch to fullscreen. An empty size is never kept, and a size that changes across a refresh is logged (`[ui] HUD: '<text>' ... measured WxH, was WxH`).
- **The game's widgets draw over the canvas.** `core::game_hud_rects` holds where `GSS_PlayerOverlay_WBP` puts them, read from its canvas slots, in 1080p units: money, popularity level and airplanes along the top left (x 20 to 514, y 24 to 108), the dirt and traffic meters under them (to y about 246), the clock top right (206 wide, 22 in from the right, y 24 to 110), the tasks and challenges column on the right (about 310 wide, 20 in, centred, up to 520 tall), the side notifications on the left (`GSS_NotificationManager_WBP`, 210 by 300 from 120 above the middle) and the key hints bottom left. Each gets an 8 px margin. Name tags and marker boxes slide sideways off them (or up or down when that fails), and edge chips slide along their edge (`core::clear_of`). Below 1080p the game's DPI scale is smaller than the overlay's 0.75 floor, so the rects are a little larger than the widgets there.

### Fallback: a UMG text widget

- `UWidgetBlueprintLibrary::Create`: `WorldContextObject` 0x00, `WidgetType` UClass* 0x08, `OwningPlayer` APlayerController* 0x10, `ReturnValue` UUserWidget* 0x18 (block 0x20).
- `UUserWidget::AddToViewport(int32 ZOrder 0x00)`. `UUserWidget.WidgetTree` 0x1D8, `UWidgetTree.RootWidget` 0x28, `UWidget.Slot` 0x28.
- `UTextBlock::SetText(FText InText 0x00)` (block 0x18). `FText` holds a shared reference, so it isn't plain data. Get one from `UKismetTextLibrary::Conv_StringToText` (`inString` FString 0x00, `ReturnValue` FText 0x10, block 0x28) and pass its 0x18 bytes on. That leaks one reference per call, which is fine for text set once and wrong for text set every frame.
- The game has no bare "text only" widget class. Either construct a `UTextBlock` with an existing user widget's `WidgetTree` as outer and `UPanelWidget::AddChild` (`Content` 0x00, `ReturnValue` 0x08) it into a canvas the HUD already shows, or create a bare `UUserWidget` and build its tree.
- **Use the HUD canvas for text and UMG only for things the player clicks.**

### Runtime checks

- [x] The BP `ReceiveDrawHUD` hook fires every frame (about 60 a second) with the window size (1280x720 windowed), and `DrawText`, `DrawRect` and `GetTextSize` from inside it show. `bShowHUD` stays true.
- [x] F1 only hides the widgets: it calls `GSS_NewHud:ToggleHudWidgets(Collapsed)`, then `(SelfHitTestInvisible)` to show them again. `bShowHUD` stays set, so canvas text stays unless we follow that call. Photo mode makes the same two calls on entry and exit. `Overlay` hides while the HUD's widgets are collapsed or hidden.
- [x] The pause menu, the options and load screens draw over our text (blurred), which is fine. The top centre is free in game.
- The menu map has a plain engine `HUD` actor. Whether the base `/Script/Engine.HUD:ReceiveDrawHUD` fires there is deferred (see the end).

## 2. Pause

### Everything that can pause the world

| Function or field | Kind | Parameters (offset) / notes |
|---|---|---|
| `GSSPlayerCharacter:SetPauseMenu` | native | `NewPauseMenu` UUserWidget* 0x00. Runs when the ESC menu opens and when it closes, and the world really pauses (`time.md`). Field `PauseMenu` TSoftObjectPtr 0x0A40 |
| `GSSPlayerCharacter:GetPauseMenu` | native | `ReturnValue` UUserWidget* 0x00 |
| `GSSPlayerCharacter:EscapeAction`, `OnEscapeClicked` | native | No parameters. `OnEscapeClicked` is overridden by `PlayerCharacter_BP_C:OnEscapeClicked`, fed by `InpActEvt_Escape_K2Node_InputActionEvent_12(FKey)` |
| `GSS_NewHud:OnEscapeDown` | native | `IsPressed` bool 0x00. First call in the ESC path |
| `GameplayStatics:SetGamePaused` | engine | `WorldContextObject` 0x00, `bPaused` bool 0x08, `ReturnValue` bool 0x09 |
| `GameplayStatics:IsGamePaused` | engine | `WorldContextObject` 0x00, `ReturnValue` bool 0x08 |
| `GameplayStatics:SetGlobalTimeDilation` | engine | `WorldContextObject` 0x00, `TimeDilation` float 0x08 |
| `GameplayStatics:GetGlobalTimeDilation` | engine | `WorldContextObject` 0x00, `ReturnValue` float 0x08 |
| `APlayerController::SetPause(bool, FCanUnpause)` | engine C++ | Not a UFunction, so no UE4SS function hook can see it. `PlayerController:Pause` (console `pause`) and `ServerPause` are UFunctions |
| `AWorldSettings.PauserPlayerState` | field 0x0370 | `UWorld::IsPaused` reads it. `Pauser` 0x0348 is the deprecated copy. `TimeDilation` 0x02E8. Reach it through `UWorld.PersistentLevel`, then `ULevel.WorldSettings` 0x0258 |
| `AGameModeBase.bPauseable` | field, byte 0x2A8, third bit | `AllowPausing` returns `bPauseable` or standalone, so it can't stop a pause in a standalone game |
| `UGlobalEventSubsystem.OnGamePauseChanged` | native delegate 0x0210 | Signature `(bool bPauseEnabled)`. Broadcast from `GSSGameInstance_BP_C:ExecuteUbergraph_GSSGameInstance_BP`, which also calls `SetGamePaused` (bytecode; around the loading screen, hypothesis). `BP_LockPickingComponent_C` listens to it |
| `IngameMenuContainerWidgetBP_C:ResumeGame` | BP | `/MenuSystemPro/Blueprints/UI/Menus/Ingame/IngameMenuContainerWidgetBP`. Members: `DecisionDialogWidgetBP` 0x608, `IngameMenuOverviewWidgetBP` 0x610, `MenuCanvasPanel` 0x618, `OptionsMenuWidgetBP` 0x620, `SaveMenuWidget` 0x628, `WBP_AchievementsMenu` 0x630 |
| `IngameMenuOverviewWidgetBP_C` | BP | `MainButton_C` buttons: `AchievementsButton` 0x608, `LoadButton` 0x628, `MainMenuButton` 0x630, `OptionsButton` 0x640, `QuitButton` 0x660, `ResetPlayerPosButton` 0x668, `ResumeButton` 0x670, `SaveButton` 0x678. `PauseTitleText` 0x658, `IngameMenuWidget` 0x688, `SaveGameOpened` 0x690. Functions `ResumeManualCall`, `OnKeyDown`, `ShowSaveLoadWindow`, one `BndEvt__..._OnClicked` per button |
| `GSSPlayerCharacter:SetIsInPhotoMode(bool 0x00)`, `GetIsInPhotoMode`, `CustomOpenPhotoMode`, `SetPhotoModeActive(bool)` | native | Photo mode (key P). Delegate `OnSetPhotoModeActive` 0x558 |
| `BPC_PhotoMode_C` (`/Game/AdvancedPhotoMode/Blueprints/BPC_PhotoMode`) | BP component | `bPauseGameInPhotoMode` 0x0D9, `bPauseGameInGallery` 0x108, `PauseGameMethod` 0x109 (`E_PauseGameMethod`: `NewEnumerator0` / `NewEnumerator1`, names stripped). `TogglePauseGame()`, `PhotoModeOpened(float CurrentTimeDilation)`. So one of the two methods is probably time dilation |
| `UEngine.bPauseOnLossOfFocus`, `AHUD.bLostFocusPaused` | engine | Pause when the window loses focus. The probe logs the engine flag |

### Ranking for co-op (keep the menus, never pause the world)

1. **Post-hook `GSSPlayerCharacter:SetPauseMenu`** (native, `HookRegistry` post observer). Afterwards, if `IsGamePaused` or `PauserPlayerState` is set, call `SetGamePaused(world, false)`; if the dilation isn't 1, set it back. The menu, its input mode and the close path stay the game's own. This is one call site that fires on every ESC.
2. **Tick guard** in `CoopController::tick` while a session is up: read `PauserPlayerState` (0x0370) and the global dilation, and undo either one. This catches what the hooks can't see, such as photo mode and direct C++ calls, one frame late.
3. **Block `SetGamePaused(true)` at the UFunction.** UE4SS function hooks only see calls made through ProcessEvent or the Blueprint VM, so this catches BP callers (photo mode, menus) but not a native call inside `SetPauseMenu`. It's useful only as a supplement.
4. **Don't skip `SetPauseMenu` itself.** `GetPauseMenu` and the ESC close path depend on it.

Shipped as 1 and 2 in `game/ui/PauseGuard`: the `SetPauseMenu` post hook plus a per-frame check that undoes any pause during a session, and resets the time dilation while the pause menu is open.

Hooks the probe logs, with the pause state after each call: `GSS_NewHud:OnEscapeDown`, `GSSPlayerCharacter:OnEscapeClicked` / `EscapeAction` / `SetPauseMenu` / `SetIsInPhotoMode` / `CustomOpenPhotoMode`, `PlayerCharacter_BP_C:OnEscapeClicked`, `GameplayStatics:SetGamePaused` / `SetGlobalTimeDilation`, `PlayerController:Pause`, `IngameMenuContainerWidgetBP_C:ResumeGame`, `IngameMenuOverviewWidgetBP_C:ResumeManualCall` / `Construct`, and `BPC_PhotoMode_C:TogglePauseGame`. It also polls the state every 200 ms, so a pause from native code still shows up.

### Runtime checks

- [x] ESC is `SetGamePaused(true)`: the pauser becomes the local `GSSPlayerState`, dilation stays 1. Order: `GSS_NewHud:OnEscapeDown`, `SetGamePaused(true)`, `IngameMenuOverviewWidgetBP_C:Construct`, `SetPauseMenu(menu)`, `PlayerCharacter_BP_C:OnEscapeClicked` returns.
- [x] `SetGamePaused` is a UFunction call from the BP `OnEscapeClicked`, before `SetPauseMenu`, so the post hook on `SetPauseMenu` runs after the pause and undoes it in the same frame. Resume runs `SetGamePaused(false)`, `SetPauseMenu(null)`, then `ResumeGame`.
- [x] Photo mode pauses the same way: `SetIsInPhotoMode(true)`, then `SetGamePaused(true)` with the photo mode component as world context (`TogglePauseGame` isn't involved). There's no pause menu, so only `PauseGuard`'s tick undoes it during a session, also within the frame.
- [x] With the world running under the menu, Options and Load open and back out normally and Resume closes the menu. Save wasn't pressed, to leave the test saves alone.
- [x] `bPauseOnLossOfFocus` is false and `bPauseable` true.

## 3. Main menu

### Widgets

`MainMenuContainerWidgetBP_C` (`/MenuSystemPro/Blueprints/UI/Menus/Main/MainMenuContainerWidgetBP`, size 0x660):

| Member | Offset | Type |
|---|---|---|
| `DecisionDialogWidget_NewGame` / `_QuitGame` | 0x608 / 0x610 | `UDecisionDialogWidgetBP_C*` |
| `DLC_Widget` | 0x618 | `UDLC_Widget_C*` |
| `IntroWidgetBP` | 0x620 | `UIntroWidgetBP_C*` |
| `MainMenuOverviewWidgetBP` | 0x628 | `UMainMenuOverviewWidgetBP_C*` |
| `MenuCanvasPanel` | 0x630 | `UCanvasPanel*` |
| `OptionsMenuWidgetBP` | 0x638 | `UOptionsMenuContainerWidgetBP_C*` |
| `SaveMenuWidget` | 0x640 | `USampleMenuWidgetBP_C*` (the load screen) |
| `VersionID` | 0x648 | `UTextBlock*` |
| `WBP_MapSelection` | 0x650 | `UWBP_MapSelection_C*` |

Functions: `ShowLoadingScreen(bool)`, `PlayBGM`, `RunBenchmark`, `StartNewGame`, `OnNavigationEnter/Exit`, `Construct`, `Destruct`, `OnInitialized`, `RefreshBindings`, `CheckGamepadType`, and the decision dialog `BndEvt` accept and decline handlers.

`MainMenuOverviewWidgetBP_C` (`/MenuSystemPro/Blueprints/UI/Menus/Main/MainMenuOverviewWidgetBP`, size 0x7A8):

| Member | Offset | Type |
|---|---|---|
| `ContinueButton`, `DLCButton` | 0x608, 0x610 | `UMainButton_C*` |
| `GameLogo` | 0x618 | `UImage*` |
| `LoadGameButton` | 0x620 | `UMainButton_C*` |
| `MainButtonsVerticalBox` | 0x628 | `UVerticalBox*` |
| `MainMenuBorder`, `MenuCanvasPanel` | 0x630, 0x638 | `UBorder*`, `UCanvasPanel*` |
| `NewGameButton` | 0x640 | `UMainButton_C*` |
| `Newsfeed` | 0x648 | `UWBP_Newsfeed_C*` |
| `OptionsButton` | 0x650 | `UMainButton_C*` |
| `PrologIMG` | 0x658 | `UImage*` |
| `QuitButton` | 0x660 | `UMainButton_C*` |
| `SeparatorBorder` | 0x668 | `UBorder*` |
| `WBP_AdvertIconNew` | 0x670 | `UWBP_AdvertIcon_C*` |
| `WBP_NewsButton_Facebook` / `_Instagram` / `_X` / `_YT` / `Discord` | 0x678 to 0x698 | `UWBP_NewsButton_C*` |
| `MainMenuWidget` | 0x6A0 | `UMainMenuContainerWidgetBP_C*` |
| `LoadedLevelName` | 0x6A8 | `FName` |
| `NewVar_0` | 0x6B0 | `FSavedSlotStruct` (0xC8). Stays empty; not the Continue target |
| `bCanBeLoaded` | 0x778 | bool (DLC check result, `Check DLCCompability`) |
| `MapSelectionWIdget`, `Level Name` | 0x780, 0x788 | `UWBP_MapSelection_C*`, `FName` |
| `PopupTimer`, `BlockTimer` | 0x790, 0x7A0 | `FTimerHandle` |
| `bShowAdvertPopupWhenNavigatedTo`, `bShouldRebuildNavigationOnWhenNavigatedTo` | 0x798, 0x799 | bool |

Functions: `UpdateContinueButton`, `ToggleContinueButton(bool bIsContinueButtonEnabled)`, `StartNewGame`, `OnMapSelected(FName)`, `RebuildNavigation(bool IsEnabled)`, `BackButtonHandling`, `ShowDecisionDialog`, `SetGlobalSettings`, `ResetGraphicsSettings`, `Check DLCCompability`, `PreConstruct`, `Construct`, `OnInitialized`, `OnPressedBack`, `OnNavigationEnter/Exit`, `OnGlobalSettingsApply`. There is one `BndEvt__<Button>_..._OnClicked__DelegateSignature` per button: `ContinueButton` (`_1`), `NewGameButton` (`_2`), `QuitButton` (`_3`), `OptionsButton` (`_0`), `LoadGameButton` (`_5`), the DLC button, the news buttons and the advert icon.

Both menus derive from `UInteractableMenuWidgetBP_C`: `PreviousMenu` 0x5C8, `InteractableUserWidgets` TArray 0x5D0 (keyboard and gamepad navigation order), `MenuCanvasPanelWidget` 0x5E0, `LastSelectedUserWidget` 0x5F0, `DefaultSelectedUserWidget` 0x5F8, `SetupNavigation`, `SetInteractableUserWidgetReferences(UPanelWidget*)`, `HoverSpecificWidget`.

### The button class

The buttons in `MainButtonsVerticalBox` are **`MainButton_C`** (`/MenuSystemPro/Blueprints/UI/Widgets/MainButton`), a widget blueprint, not a plain `UButton`.

| Member | Offset | Notes |
|---|---|---|
| `OnHovered` | 0x5C8 | BP dispatcher (from `UInteractableUserWidget_C`) |
| `OnClicked` | 0x5D8 | BP dispatcher. The overview's `BndEvt__ContinueButton_..._OnClicked` is bound to it |
| `OptionName`, `OptionDescription` | 0x5E8, 0x600 | FText |
| `SelfIndex` | 0x618 | int32 |
| `Previous/Next/First/LastInteractableWidget` | 0x620 to 0x638 | navigation links |
| `ParentMenuWidget` | 0x658 | |
| `bIsWidgetEnabled` | 0x668 | `EnableWidget(bool)` |
| `ButtonText` | 0x678 | `UTextBlock*` |
| `MainButton` | 0x680 | the inner `UButton*` |
| `Onhover_IMG`, `OuterBorder` | 0x688, 0x690 | |
| `Text` | 0x698 | FText, the label. `SetupButtonText()` and `PreConstruct` presumably copy it into `ButtonText` |
| `MainButtonBgColor`, `MainButtonHighlightColor` | 0x6B0, 0x6C0 | FLinearColor |

- **Capitals:** the labels are upper-cased by MenuSystemPro's `OnlyUppercase` font setting (a field of `GlobalInteractableUserWidget_C` at 0x478, also an out parameter of `GetGlobalFonts`). `MainButton_C:SetGlobalSettings` passes `ButtonText` to `GlobalInteractableUserWidget_C:SetTextAppearence(TextObject, Font, Color)`, whose locals include `CallFunc_TextToUpper_ReturnValue`: it upper-cases the text that is there when the button is built, once. A label set later with `SetText` keeps its case. That is why our rows (labelled after they were built) showed mixed case while Reset to defaults and Back (labelled before) showed capitals.
- **Click path:** the inner `UButton` click runs `MainButton_C:BndEvt__Button_0_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature`, which presumably broadcasts `OnClicked`. Enter and gamepad A go through `OnPressedSelect`.
- **`UButton` delegates:** `OnClicked` 0x3C8, `OnPressed` 0x3D8, `OnReleased` 0x3E8, `OnHovered` 0x3F8, `OnUnhovered` 0x408. `IsPressed` `ReturnValue` bool 0x00.

### Save loading

Static reading, confirmed by the probe (see the runtime checks):

- **Continue:** `UpdateContinueButton` then `ToggleContinueButton(enabled)` decide whether the button is enabled. Its click handler is `BndEvt__ContinueButton_K2Node_ComponentBoundEvent_1_OnClicked__DelegateSignature`.
- **Load Game:** `BndEvt__LoadGameButton_..._5` opens `SaveMenuWidget` with `WBP_SaveScreen_C` (`/Game/UI/WBP_SaveScreen`: `CreateSaveSlots(UGSSGameInstance*)`, `InitSaveLoad(bool Save)`, `ButtonArray` 0x690, `GameInstanceREF` 0x670). Each row is a `WBP_SaveSlot_C` (`/Game/UI/WBP_SaveSlot`: `SaveStructure` FSavedSlotStruct 0x2C8, `ForSave` 0x2C0, `IndexSlot` 0x3A0, `bCanBeLoaded` 0x3A4, `LoadSlot()`).
- **Both** end in `GameplayStatics:OpenLevel(DemoMapka, Options='DemoMapka')` (`findings.md`).

Game instance side (`/Script/GSS2.GSSGameInstance`, all native):

| Function or field | Parameters (offset) |
|---|---|
| `InitLoadGame` | `USaveGame` FString 0x00 |
| `ShowLoadScreen` | `bCondition` bool 0x00, `MapToOpen` FName 0x04 |
| `StartLoadingGame`, `LoadGameState`, `FinishLoadingGame`, `LoadLastIndexMap` | none |
| `GetLastSaveGame` | `ReturnValue` FSavedSlotStruct 0x00 (0xC8) |
| `GetPathToLatestSave` | `bRelative` bool 0x00, `ReturnValue` FString 0x08 |
| `GetSaveSlotIndex` | `GameMapName` FString 0x00, `ReturnValue` int32 0x10 |
| `IsAlreadyLoading` | `ReturnValue` bool 0x00 |
| fields | `bIsGameLoading` 0x1A8, `SaveGameInstance` 0x218, `SaveSlots` USaveSlot* 0x220, delegates `OnStartGameLoad` 0x308, `OnFinishGameLoaded(bool)` 0x318 |

- `FSavedSlotStruct` (0xC8): `uID` FString 0x00, `IndexSlot` int32 0x10, `SaveSlotName` FText 0x18, `GameMapName` FString 0x30, `RealTime` FDateTime 0x40, `GameTime` FTimeStruct 0x48, `ActivatedDLCs` 0x58, `LevelName` FString 0x68, `ConnectedSaveSlotsForOtherLevels` TMap 0x78.
- `USaveSlot` (stored in `SaveSlots.sav`): `SavedSlotStruct` TArray 0x28, `IDSlots` TArray<int32> 0x38.
- Files in `%LOCALAPPDATA%\GSS2\Saved\SaveGames\`: `SaveSlots.sav` (the index), `GameSave_<n>_DM.sav` and `AutoSave<n>_DM.sav` (DM is DemoMapka).

**The latest save:** `GetLastSaveGame` is the obvious source and is probably what `UpdateContinueButton` uses. Its return value owns strings, so calling it from `FunctionCall` would leak them. It's simpler to read `GSSGameInstance.SaveSlots.SavedSlotStruct` in place and take the highest `RealTime` (int64 ticks at 0x40), or read `NewVar_0` after `UpdateContinueButton`.
**The easiest way to load it from our button** is to run the Continue handler itself: ProcessEvent on the overview's `BndEvt__ContinueButton_..._1` (no parameters). That does exactly what Continue does, including the DLC check and the loading screen.

### New game (bytecode)

- **New Game button:** `BndEvt__NewGameButton_K2Node_ComponentBoundEvent_2_OnClicked__DelegateSignature` (ubergraph 2837). If `GetLastSaveGame().GameMapName` is not empty it shows `DecisionDialogWidget_NewGame`, whose accept runs the map choice; with no save it goes to the map choice (`WBP_MapSelection`) and `StartNewGame` directly. `StartNewGame` binds `OnMapSelected` to every map button.
- **`OnMapSelected(MapToOpen)`** (FName; the base game's button passes `/Game/DriveableCar_basic/Maps/DemoMapka`): sets `Level Name`, adds `LoadingScreenWidgetBP_C`, waits 1 s, removes the map choice, calls `NewGameTransition` on the menu cameras, then `OpenLevel(Level Name, false, "")`, game-only input and no cursor.
- **Shipped:** the Host list has **Host: new game**, which runs the New Game handler (so the game's confirm dialog and map choice show as usual). A pre hook on `OnMapSelected` tells `MainMenuButtons` a map was picked, and `CoopController` then hosts once the new world is up, during its intro. A joiner that must watch the intro calls `OnMapSelected` itself with the host's level (`MainMenuButtons::start_new_game`); that skips the dialog and the map choice, and the hook ignores that call. *(Unverified in game: `OnMapSelected` without the map choice open; it removes the `MapSelectionWIdget` it never made, which should only log "Accessed None".)*

### Recipe: two extra buttons

1. **Find the overview:** take `MainMenuOverviewWidgetBP_C` after its `Construct` (post observer) and rebuild the buttons each time, because they die with the menu map.
2. **Create, don't clone:** call `WidgetBlueprintLibrary::Create(overview, LoadGameButton.GetClass(), local PC)`. A fresh `MainButton_C` binds its own inner button, and its `OnClicked` dispatcher has no listeners.
   - Cloning with `StaticConstructObject(Template = LoadGameButton)` copies every property, including the `OnClicked` invocation list (the clone would open Load Game) and the `WidgetTree` and `Slot` pointers (shared with the template).
   - If cloning is ever needed, zero `OnClicked` (a `TArray<FScriptDelegate>`, 0x10 at 0x5D8) and `Slot` before use. Create is the safer path.
3. **Label:** write `Text` (0x698) before the widget is added, so `PreConstruct` applies it. Or call `SetupButtonText()`, or `ButtonText.SetText(FText)` (see section 1 for building an FText).
4. **Add:** `UVerticalBox::AddChildToVerticalBox` (`Content` 0x00, `ReturnValue` UVerticalBoxSlot* 0x08).
   - Copy the template slot's `Size` 0x38, `Padding` 0x40, `HorizontalAlignment` 0x58 and `VerticalAlignment` 0x59 with `SetSize`, `SetPadding`, `SetHorizontalAlignment` and `SetVerticalAlignment`.
   - There is no `InsertChildAt` UFunction, so new buttons land at the end, after the social links row. To put them after Load, `RemoveChild` each widget after Load, `AddChildToVerticalBox` it again and restore its slot's size, padding and alignment.
5. **Navigation:** mouse clicks work without it. For keyboard and gamepad, call `RebuildNavigation(true)` on the overview, which rebuilds `InteractableUserWidgets` (checked: the arrow keys reach the new buttons).
6. **Clicks:** add a post observer on `MainButton_C:BndEvt__Button_0_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature` and on `OnPressedSelect`, and compare `self` with our two widgets. Both are needed (see the runtime checks). Polling `IsPressed` on `button.MainButton` only sees the mouse.

Shipped in `game/ui/MainMenuButtons` (buttons, placement, clicks, Continue, New Game) and `game/ui/MenuWidgets` (widget creation and labels). **Host co-op** opens the co-op worlds screen (below); its hosting choices are **Host: invite Steam friends** and **Host: room code**, and a new game starts from **New world**.

The status line under the buttons follows a join (`core::UiState::menu_line`): looking for the game, connecting, waiting for the world, downloading with a percentage, loading, "The host is watching the intro. Their world follows in about N s..." while the host holds the request for its intro, and "Starting a new game: you watch the intro too, then load the host's world..." when the joiner starts its own. In game the status bar shows "Host is watching the intro" or "After your intro" as the join's step.

### Runtime checks

- [x] Continue: the inner click, `BndEvt__ContinueButton_..._1`, `GetLastSaveGame`, `InitLoadGame("AutoSave12_DM")`, then `OpenLevel(DemoMapka)`. `InitLoadGame` gets the save's file name (`GameMapName`), not the `uID` (every slot's `uID` reads `0`). `LoadSlot` wasn't run.
- [x] `NewVar_0` stays empty after `UpdateContinueButton`, so it isn't the Continue target; Continue reads `GetLastSaveGame` itself. The menu runs `UpdateContinueButton` and enables Continue only once the intro screen ("press any key") is dismissed.
- [x] `Create` and `AddChildToVerticalBox` give a button styled like the others with our label. After `RebuildNavigation` the arrow keys reach our buttons in box order.
- [x] A mouse click runs only the inner `BndEvt__Button_0_..._OnButtonClickedEvent` (self is the `MainButton_C`); Enter and gamepad A run only `OnPressedSelect`. Neither runs for the other input, so `MainMenuButtons` hooks both and compares `self`. Polling the inner button's `IsPressed` missed Enter.
- The game's box order is Continue, New Game, Load, `SeparatorBorder` (a hidden spacer), Options, DLC, Quit, then `Border_45` (the social links row). `MainMenuButtons` puts ours after Load by taking out everything after it and adding it back with the same slot size, padding and alignment.
- `FindFirstOf("MainMenuOverviewWidgetBP_C")` can return the menu blueprint's template (`MainMenuContainerWidgetBP_C:WidgetTree.MainMenuOverviewWidgetBP`), which has no buttons. Pick the instance whose `LoadGameButton` is set.

### Co-op worlds screen

**Host co-op** opens a screen for the host's co-op worlds (`save.md`, "Co-op worlds"). It is drawn in the menu's own button box with the game's own widgets, so it looks and navigates like the rest of the menu.

- **Why not the game's save screen:** `WBP_SaveScreen_C` and its rows (`WBP_SaveSlot_C`) were the first choice and were dropped.
  - A row's `Construct` calls `GameplayStatics:LoadGameFromSlot(GameMapName)` for its DLC check, which looks in `SaveGames` (the worlds live elsewhere).
  - Its button handlers call `InitLoadGame`, `DeleteSaveGame` and `SaveGame` straight away, so every one would need a blocking hook.
  - Each row needs a hand-built `FSavedSlotStruct` (an `FText` and a `TMap` inside), and the screen is a separate menu with its own back handling.
- **How it is built** (`game/ui/WorldsMenu`, made once per menu with the other buttons): a title and a note (`TextBlock`s in the overview's `WidgetTree`, styled as in "Readability" below), five row buttons (`MainButton_C` made like the Host button) each with a detail line under it, a name box (`EditableTextBox`, as the room code box) and the action buttons. While the screen is open every other child of `MainButtonsVerticalBox` is collapsed and put back as it was on close (`hide_others`, `unhide`).
- **Paging, not scrolling:** five rows a page and a **More...** button. A `ScrollBox` would take the rows out of the box that `RebuildNavigation` walks, so the arrow keys and the gamepad would not reach them.
- **Pages:**
  - **List:** title "Co-op worlds", one row per world, newest first (name, then "Base map, day 12, $4,310. Played by bellaouzo and Sam 2 hours ago.", or "Not saved yet." for a new game never saved), **New world**, **Back**.
  - **World** (a row clicked): **Host: invite Steam friends** and **Host: room code** (only when the world has a save), **Rename**, **Delete**, **Back**.
  - **New:** **Start a new game** (the game's own map choice, then hosting as before) and **Start from a save** (the list of saves, "Day 12, saved 13 Dec 19:53", with "with its co-op players' records" when it has some; a click copies it into a new world and shows it).
  - **Rename:** the name box filled with the name, **Save name**. Names are cut to 40 characters; an empty one is refused.
  - **Delete:** "Delete 'NAME'?" with **Delete for good** and **Back**, which has the focus.
- **Back** goes up one page; on the list it closes the screen and brings the game's buttons back. The note shows what happened ("Renamed.", "Could not load it: ...").
- **Clicks** are the same two post hooks as the other buttons; `MainMenuButtons` hands its world clicks to `CoopController::handle_world_choice` (`game/CoopWorldHost.cpp`).
- If the screen cannot be built, Host co-op falls back to hosting the latest save as before.
- *Unverified in game:* the focus after a page change, keyboard and gamepad paths through collapsed buttons, and the game's New Game map choice opening over the screen.

### Co-op keys screen

**Co-op keys** (under Join co-op) opens a page for the co-op keys (section 4), built the same way as the worlds screen (`game/ui/KeysMenu`): a title, a note, one `MainButton_C` row per key labelled "Host: F6" with a detail line under it, **Reset to defaults** and **Back**. The game's buttons are collapsed while it is open.

- **Rebinding:** a row click (mouse, Enter or gamepad A) starts a rebind in `game/ui/CoopKeys`. The row reads "press a key..." and the note "Press the new key for Host. Esc cancels."
  - The next key pressed becomes the key, with the Ctrl, Shift and Alt held at that moment. A modifier counts on its own when it is let go with nothing pressed in between, so Left Alt can be bound.
  - Esc cancels, and so does any press of one of the screen's buttons while it waits. After 10 s with no key nothing changes.
  - Keys already down when the rebind starts (the Enter that pressed the row) don't count until they are pressed again. A key that the rebind took is also a press of the focused button (Enter, Space); that press is dropped.
  - While a rebind waits, a block hook on `MainMenuOverviewWidgetBP_C:OnPressedBack` skips the menu's own back action, so Esc only cancels. *(Unverified in game: whether Esc reaches `OnPressedBack` on the main menu at all.)*
- **Saving:** a new key is written to `[Keys]` in `GSSCoop.ini` at once and works straight away (the keys are polled, see section 4). The note says "Host is now F7.", with "F7 is also used by ..." when it clashes.
- **Clashes** are warned about, not refused: another co-op key, or a key in the table in section 4 (`platform::known_key_use`). The row's detail line starts with "Also used by the game's quick save." while it lasts.
- **Co-op tab:** the ImGui tab has the same rebinding under **Keys** (a table with Change, Cancel and Reset keys to defaults). The tab only queues `cmd::CaptureKey`, `CancelCapture` and `ResetKeys`; the rebind itself runs on the game thread, and the keys reach the UE4SS window too since it belongs to the game's process.
- If the page can't be built, the Co-op keys button stays hidden and the log says to use `GSSCoop.ini` or the Co-op tab.
- *Unverified in game:* the look, the focus after a rebind, Esc on the main menu, and keys typed while the UE4SS window has focus.

### Readability

The co-op pages are drawn straight over the bright menu map, so `game/ui/MenuStyle` gives them a backing and gives every text the mod adds a shadow. All of it goes through reflection: UMG `Border`, `TextBlock` and their slots (`research/dumps/build-22000268-full/CXXHeaderDump/UMG.hpp`, enums in `Slate_enums.hpp`).

- **Panel:** the first time a co-op page opens (Join co-op, Join with a room code, Co-op keys, Host co-op), `make_backdrop` wraps `MainButtonsVerticalBox` in two new `Border`s. The outer one takes over the box's slot in its parent, whatever panel that is: the slot's `Size`, `Padding`, alignments, `LayoutData`, `bAutoSize` and `ZOrder` are copied through their setters (`SetLayout` and the rest), and children after the box are taken out and put back to keep the order, since panels have no insert. The inner one is the panel. `show_backdrop` turns it on and off:
  - **Open:** `#141417` at 65 % (the HUD's panel colour), padding 28 left and right, 20 top, 24 bottom, and the outer border packs it to the top left (`HAlign_Left`, `VAlign_Top`), so it is only as big as the page.
  - **Closed** (the game's own menu, and the join progress): no colour, no padding, both borders fill, so the game's layout is what it was. Both are `SelfHitTestInvisible`.
  - Wrapping takes the column out of Slate and back, which drops the keyboard focus. It is done on a page change, and every page sets the focus again on the next tick. `RebuildNavigation` is unaffected: it hands `MenuCanvasPanel` to `SetMenuAndChildReferences`, and `SetInteractableUserWidgetReferences` walks into any panel child (its locals cast to `PanelWidget`), so the Borders are walked through.
  - The log says which panel class the column sits in ("co-op screens: a dark panel behind the button column (which sits in a ...)"). If the wrap fails, the pages work as before without the panel.
- **Join pages:** Join co-op and Join with a room code now collapse the game's buttons like the other co-op pages and have a title.
- **Text** (`add_menu_text`, sizes relative to the buttons' font size from `ButtonText.Font`):

| Kind | Size | Colour | Spacing (on the template button's slot padding) |
|---|---|---|---|
| Title | the buttons' | `MainButtonHighlightColor`, in capitals when the buttons are | 4 more above, 2 below; at least 600 wide (`SetMinDesiredWidth`), so the panel is |
| Note (status: "Host is now F6.", "Renamed.") | 65 % | the highlight colour 60 % of the way to white (pale amber) | its own line: 2 above, 14 below |
| Help under a row | 55 % | light grey `#C4C4CC` | indented 24, 0 above, 12 more below |

- Notes wrap at 600 and help lines at 576 (600 less the indent), with `AutoWrapText` on as well, so a narrow column still wraps.
- **Shadows:** `SetShadowOffset` and `SetShadowColorAndOpacity`, black at 80 %, offset 2 for titles and button labels, 1 for notes, help and the status line. The room code and world name boxes keep their own dark fill (`FEditableTextBoxStyle` has no shadow).
- **Casing:** our buttons follow the menu's. When the game's Load Game label reads in capitals (or, if it can't be read, `OnlyUppercase` is set on the template), `style_button_label` sets `TextTransformPolicy` to `ToUpper` on each of our `ButtonText`s, so labels set later (rows, "Host: F6") match. The log line "co-op screens: labels in capitals, text sizes ..." gives the choice and the sizes.
- *Unverified in game:* all of the above.

### Version label

`game/ui/VersionLabel` shows the GSSCoop version (`core::version_line`) on the menus, so a bug report can say which build it came from.

- **Main menu:** the game prints its own build in `MainMenuContainerWidgetBP.VersionID`, a `TextBlock` on the container's `MenuCanvasPanel` set in `Construct` from `GSSFunctionLibrary:GetGameVersion` (with a `D` after it in unpackaged builds). Its slot is anchored to the bottom left, offset (5, -5), 500 x 12, alignment (0, 1), and its font is Roboto Light 8 (`extracted/.../MainMenuContainerWidgetBP.json`). Our `TextBlock` goes on the overview's own `MenuCanvasPanel` (which fills the container's), so it only shows on the menu's main page and its co-op pages, not on Options, Load or the map choice. It copies `VersionID`'s `Font`, `ColorAndOpacity`, `ShadowOffset` and `ShadowColorAndOpacity`, takes its slot layout through `SetLayout` and moves up one line (12 plus 2), so it sits right above the game's version. The button column is 80 in from the left with 60 padding below it, so nothing of the game's or ours is in that corner.
- **Text:** "GSSCoop 0.6.0-beta", " (dev build)" when the updater did not find a release install, then ", update available", ", updating" or ", restart to update" from the updater's phase. Until the updater reports, `k_mod_version` alone.
- **Pause menu:** a post hook on `GSSPlayerCharacter:SetPauseMenu` (the menu is made again on every Escape) puts the same label on `IngameMenuContainerWidgetBP.IngameMenuOverviewWidgetBP.MenuCanvasPanel`, at the spot of the main menu's `VersionID`, with the look copied there. The pause menu has no version text of its own.
- **In game:** nothing stays on screen. The player list (Left Alt) shows "GSSCoop 0.6.0-beta" without the update note in the middle of its footer, size 12 in `k_text_off`, between the transport and the room code, and leaves it out if it would touch either. It is part of the overlay, so `ShowHud=off` hides it.
- Both labels are `HitTestInvisible`. The log says "GSSCoop version shown in the main menu's bottom left corner" and the same for the pause menu, once each.
- *Unverified in game:* all of it, and whether the pause menu has anything of its own in that corner (its layout was not extracted).

## 4. Free keys

The player's `%LOCALAPPDATA%\GSS2\Saved\Config\WindowsNoEditor\Input.ini` lists every action mapping (the axis mappings come from the pak's `DefaultInput.ini`, which hasn't been extracted).

- **Keyboard keys the game binds:** A, B (`ForceCrashButton`), C, E, F, H, I, L, M, P (photo mode), Q, R, T, V, X, Z, Tab (`CircularMenu`), Enter, Escape, Left Shift, Space Bar, F1 (`HideUI`), F7 (`ReportBug`), the mouse buttons and the wheel.
- **Movement:** WASD is almost certainly bound through the axis mappings.
- **Also taken:** F5 and F9 (quick save and load) ignore modifiers. F9 reloads the last save, so a joined client should not have it (`save.md`). F10 is the Windows menu. Tilde is the UE4SS console (`ConsoleEnablerMod`). UE4SS also uses Ctrl+J, Ctrl+H, Ctrl+O, Ctrl+R and Ctrl+Numpad 7/8/9. F6, F8 and Y (chat) are ours, and CoopProbe uses Ctrl or Shift with F2, F3, F4, F6, F8 and F11.
- **Free:** G, J, K, N, O, U, Y, Caps Lock, Left Alt, Insert, Home, Page Up, Page Down, and plain F2, F3 and F4 (CoopProbe only uses them with Ctrl or Shift). F12 is Steam's default screenshot key.

**Pick: hold `Left Alt`** for the player list, which is the common "show more info" key and has no game binding. If Alt-Tab clashes are a problem, use `U` or `K` instead.

- `RegisterKeyBind` only reports key-down, so holding needs polling.
- **C++:** `GetAsyncKeyState` inside the existing focus check. Shipped: `hud/Overlay` reads the PlayerList key with `platform::chord_held` and `own_window_has_focus`.
- **Engine:** `APlayerController:IsInputKeyDown(FKey)`. `FKey` is `{FName KeyName; TSharedPtr<FKeyDetails>}` (0x18). Key equality only compares the name, so a block with only `KeyName` set and a null pointer works.

### Configurable keys

The co-op keys are read from `[Keys]` in `GSSCoop.ini`: `Host=F6`, `Join=F8`, `PlayerList=LeftAlt`, `WriteState=Shift+F6`, `Mark=MiddleMouse`, `Chat=Y`.

- **Names** (`platform/KeyNames`): letters, digits, F1 to F12, Numpad0 to Numpad9 and the numpad operators, Insert, Delete, Home, End, PageUp, PageDown, the arrows (Up, Down, Left, Right), Space, Tab, Enter, Backspace, CapsLock, Pause, ScrollLock, Left/Right Shift, Ctrl and Alt, the punctuation keys (Tilde, Minus, Equals, LeftBracket, ...), MiddleMouse, Mouse4 and Mouse5. `Ctrl+`, `Shift+` and `Alt+` go in front. Case and spaces don't matter; `None` turns a key off. Escape and the left and right mouse buttons can't be bound.
- **Bad names** fall back to the default with one `[GSSCoop/config]` warning each. A file without `[Keys]` gets the commented section appended on start, with the defaults.
- **Reading:** `CoopKeys` polls `GetAsyncKeyState` once a tick on the game thread, only while the game's window has focus (`platform::KeyPoller`). A press needs exactly the chord's modifiers, so Shift+F6 doesn't also fire F6. This replaced the UE4SS `register_keydown_event` binds, which are fixed once registered.
- **Known uses** for the clash warning: the game's bound keys above (W, A, S, D, B, C, E, F, H, I, L, M, P, Q, R, T, V, X, Z, Tab, Enter, Space, Left Shift, F1, F5, F7, F9), F10 (Windows), F12 (Steam screenshots), Tilde (the UE4SS console), and UE4SS's Ctrl+O, Ctrl+J, Ctrl+H, Ctrl+R and Ctrl+Numpad 7/8/9. The game's keys count with any modifiers held (seen for F5 and F9, assumed for the rest); UE4SS's only with exactly Ctrl.

## 5. Markers

A player looks at something and presses `Mark` (middle mouse by default); every player sees a marker there for 8 s in that player's colour, with what it is on, their name and the distance. Each player has one; a new one replaces it, and pressing while looking at nothing within 60 m takes it away. Off with `[Sharing] ShowOtherPlayers=off`.

- **Where it lands** (`game/players/LookTrace`): `KismetSystemLibrary:LineTraceSingle` from the camera (`PlayerCameraManager:GetCameraLocation` and `GetCameraRotation`), 6000 units ahead, on the Visibility channel, ignoring the pawn (`bIgnoreSelf`), its `HandleActor` and, while driving, the vehicle. The impact point and actor come from the raw `FHitResult` (0x88 bytes; `Distance` 0x08, `ImpactPoint` 0x18, `Actor` 0x68). A second trace on the Camera channel picks up customers and workers, whose capsules the Visibility trace may pass through (the engine's default Pawn and CharacterMesh profiles ignore Visibility); it wins only when it is nearer and hits a person. Nothing happens while the controller shows the mouse cursor (`bShowMouseCursor`: menus, the shop computer).
- **Label** (`core::marker_target`, pure): from the hit actor's class chain, else the actors it is attached to (up to 3 deep, so a car door gives Car). Trash bin (`TrashBin`), Trash (`TrashItemBase`, `00_TrashItem_C`), Pump (`FuelStation`, `FuelPistolBase`), Register (`CashShop`), Car wash (`CarWashStation`), Car (`WheeledVehicle`), Worker (`Employee_Base_C`) or Customer (`AICharacterBase`), Box (`ItemBox`), Shelf with its goods from the stand's own name (`BigStandSoftDrinks_lvl1_C` is "Shelf: Soft drinks"), a product by its base class (`FoodBase` is "Food", `SoftDrink` "Soft drink", ...), Car part (`VehiclePart`), else a plain spot. Puppets are plain spots.
- **Wire:** `PlayerMarker` (12, reliable, both ways: `u8 sender`, `Vec3 pos`, `u8 kind` 0 to 12, `str detail` up to 32 printable ASCII) and `MarkerClear` (13, `u8 sender`). A client sends to the host with sender 0; the host checks it, sets sender and passes it to everyone else. The host's own go out the same way with its id.
- **Rate and checks:** a player sends at most one every 0.5 s (`core::MarkerGate`). The host takes at most one per player every 0.3 s, and drops a marker more than 75 m (reach plus 15 m) from where that player's last transform put them; both are logged.
- **HUD** (`game/ui/hud/MarkerTags`, `ScreenEdge`): a diamond pin that pops in with a pulse ring, a stem and a box with the label (16 px) over the name and distance (13 px); the last second fades out. Off screen or behind, a chip on the edge of the safe area with a chevron, as for name tags. Boxes and chips keep clear of the game's HUD widgets the same way name tags do (section 1). Drawn under the name tags; `[Screen] ShowHud=off` hides them, `ShowNameTags` does not.
- **Sound:** `GSS_UI_OBJECTIVE_SWITCH_SFX_001` through `GameplayStatics:PlaySound2D` at 0.8 volume, for every marker placed. If it can't load or play, one warning and markers stay silent.
- **Log** (`[GSSCoop/players]`): `this player marks Pump at (x, y, z) (FuelStation_Bp_C_3)`, `player 2 marks Shelf: Soft drinks at (...)`, `this player took its marker away (nothing in reach)`, and the host's `player 2's marker ... is out of its reach; not passed on`.
- *Unverified in game:* which channel stops at customers and shelf products, the camera manager calls, the sound, and the class names of drug and other `Consumables` products (labelled "Product").

## 6. Chat

Press the Chat key (`Y`; `T` is the game's `Tip` and Enter its menus' `Enter`), type a line, Enter sends and Esc cancels. `[Screen] ShowChat=off` hides the panel and the key for that player; a host with it off still passes lines on.

### Wire

`ChatSay` (8, client to host), `ChatLine` (9, host to clients), `ChatRefused` (11, host to one client). The host runs every line through `core::clean_chat_text` (valid UTF-8, no control or text direction characters, single spaces, at most 200 bytes) and `core::ChatRateLimit` (a burst of 4, then one every 1.5 s per player), then sends `ChatLine` with the sender's id to every client, the sender included. Its own lines go the same way. A client shows its line only when it comes back, so every screen has the same lines in the same order. A refused line gets `ChatRefused` and a grey notice on the sender's screen.

Join and leave lines aren't sent: each machine diffs `Session::players()` twice a second (`core::ChatRoster`).

### Taking the keyboard

The game has no text box to borrow, and `UUserWidget` is abstract, so `ChatBox` puts a UMG `EditableTextBox` into the game's own HUD widget: `AGSS_NewHud.PlayerOverlayRef` (`GSS_PlayerOverlay_WBP_C`), whose `WidgetTree.RootWidget` is a `CanvasPanel` (`CanvasPanel_16` in the object dump). `AddChildToCanvas` gives a `CanvasPanelSlot`, anchored bottom left.

- **Input:** `WidgetBlueprintLibrary.SetInputMode_UIOnlyEx(PC, box, DoNotLock)`. UI-only sets the game viewport to ignore input, so no key or mouse reaches the pawn or the HUD's `OnEscapeDown`, and the viewport losing focus flushes held keys (no walking on). `SetInputMode_GameOnly` gives it back, which is what `GSS_NewHUD_BP` itself calls on `BeginPlay`.
- **Keys:** Enter and Escape are polled (`GetAsyncKeyState`, own window focused). On Enter the text is read once (`GetText`, `Conv_TextToString`) and the box is collapsed; the input goes back only once Enter and Escape are both up, so their release doesn't reach the game. The box opens when the Chat key is let go, so its letter isn't typed. `ClearKeyboardFocusOnCommit` is off so Enter doesn't drop the focus first.
- **Never over a menu:** it won't open while `PC.bShowMouseCursor` is set or `AGSS_NewHud.FocusedWidgets` isn't empty (the pause menu, the PC and the other screens), or while the overlay is hidden. If one of those happens while typing, or the box loses keyboard focus (a click outside it), it closes; the game mode is only given back when no game menu has taken the input.
- **Other co-op keys** are ignored while the box is open, since they would fire on typed letters.
- **Placement:** the HUD panel works in 1080p pixels scaled by `max(0.75, height / 1080)`; the slot is in Slate units, so its position and size are divided by `WidgetLayoutLibrary.GetViewportScale`, using `GetViewportSize` for the height. Both sit `k_chat_box_bottom` (240) above the bottom edge, 24 from the left.

### Panel

`hud/ChatPanel` draws on the HUD canvas, above the box: one dark row per line, the sender's name in `player_color(id)`, notices in grey, word-wrapped to 560. Closed, the newest 6 lines show for 12 s and fade over the last 2; open, the last 12 show in full (`core::ChatLog`, 50 kept).

### Runtime checks

- The overlay's root really is a `CanvasPanel` at run time (else one `[GSSCoop/chat]` error and the box stays off; lines still show).
- Focus: whether `HasKeyboardFocus` or `HasFocusedDescendants` turns true on the box a frame after it opens; if neither does, losing focus never closes it.
- The box and the panel line up at 1080p and at other heights.
- Alt-Tab while typing: whether Slate gives the focus back to the box.

## Probe: uispike.lua

`mod/CoopProbe/Scripts/uispike.lua`. It is off by default: set `UI_SPIKE = true` at the top of `main.lua`, or start the game with the environment variable `COOPPROBE_UISPIKE=1`. Lines are tagged `ui` in `probe-<role>.log`.

- **At start:** hooks the native pause and HUD visibility functions and the game instance load functions (pre and post, each with the pause state and the first parameter).
- UE4SS hot reload is off in this install (`EnableHotReloadSystem = 0`), so edits to the spike need a game restart.
- **Any map load:** hooks the Blueprint pause, resume, Continue and `LoadSlot` functions.
- **Menu map:** logs the HUD actors, the overview, the button class, the whole widget tree (class, name, slot class, visibility) and every save slot.
- **Game map:** hooks the HUD draw, draws a test line and a "tag" in front of the player, logs `bPauseOnLossOfFocus` and `bPauseable`, and logs every change of the pause state (200 ms poll).
- **Shift+F3** (main menu): adds Host co-op and Join co-op buttons, calls `RebuildNavigation`, and logs clicks on them.
- **Shift+F8:** dumps the menu again and logs the pause state.

## Deferred

- **Text on the menu map.** The menu map has a plain engine `HUD`. Whether the base `/Script/Engine.HUD:ReceiveDrawHUD` reaches ProcessEvent there was never tested: the spike only hooked it on the game map, where the Blueprint override runs instead. Nothing needs menu text; the menu buttons are UMG.

## Sources

- Headers: `research/dumps/build-22000268/CXXHeaderDump/` (files listed at the top).
- Parameter offsets: `research/dumps/build-22000268/UE4SS_ObjectDump.txt`.
- Actor dump: `research/dumps/build-22000268/*-ue4ss_actor_data.csv` (DemoMapka HUD and game mode).
