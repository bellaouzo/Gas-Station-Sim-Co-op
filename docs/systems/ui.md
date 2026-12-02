# In-game UI

> **Status:** draft (static only; nothing here has been run in game yet).
> **Sources:** dump build `research/dumps/build-22000268` (`CXXHeaderDump/GSS2.hpp`, `Engine.hpp`, `UMG.hpp`, `GSS_NewHUD_BP.hpp`, `MainMenuOverviewWidgetBP.hpp`, `MainMenuContainerWidgetBP.hpp`, `MainButton.hpp`, `InteractableUserWidget.hpp`, `InteractableMenuWidgetBP.hpp`, `IngameMenu*.hpp`, `WBP_SaveSlot.hpp`, `WBP_SaveScreen.hpp`, `BPC_PhotoMode.hpp`; parameter offsets from `UE4SS_ObjectDump.txt`), the player's `Input.ini`, `time.md`.

## Summary

Three UI features co-op needs: text on screen (player list, name tags, status), a pause menu that doesn't pause the world, and Host / Join buttons on the main menu.
This file has the class names, parameter layouts and the plan for each. `mod/CoopProbe/Scripts/uispike.lua` checks the open points in game (see the end).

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

- `DrawLine`, `DrawTexture`, `DrawTextureSimple` and `Deproject` also exist.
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

- **Hook:** in C++, a post observer on `GSS_NewHUD_BP_C:ReceiveDrawHUD` through `HookRegistry`, then draw from inside the callback. If the menu also needs text, match `ReceiveDrawHUD` in the ProcessEvent pre-callback instead. The engine calls ProcessEvent for the base `AHUD` event too, even though it has no body, so that path should also cover a plain `AHUD` *(to confirm)*.
- **FString parameters:** an `FString` is `{TCHAR* Data, int32 Num, int32 Max}`. Point `Data` at a null-terminated `wchar_t` buffer we own, with `Num = Max = length + 1`. The native thunk copies it into its own string, and since `FunctionCall` never destroys the block, the engine never frees our buffer. `FunctionCall` needs a small `set_string` helper for this.
- **Name tags:** `Project(pawn location + Z offset)`, then `GetTextSize` to centre the text, then `DrawRect` behind it and `DrawText`.
- **Player list:** draw it while the hold key is down (see section 4).

### Fallback: a UMG text widget

- `UWidgetBlueprintLibrary::Create`: `WorldContextObject` 0x00, `WidgetType` UClass* 0x08, `OwningPlayer` APlayerController* 0x10, `ReturnValue` UUserWidget* 0x18 (block 0x20).
- `UUserWidget::AddToViewport(int32 ZOrder 0x00)`. `UUserWidget.WidgetTree` 0x1D8, `UWidgetTree.RootWidget` 0x28, `UWidget.Slot` 0x28.
- `UTextBlock::SetText(FText InText 0x00)` (block 0x18). `FText` holds a shared reference, so it isn't plain data. Get one from `UKismetTextLibrary::Conv_StringToText` (`inString` FString 0x00, `ReturnValue` FText 0x10, block 0x28) and pass its 0x18 bytes on. That leaks one reference per call, which is fine for text set once and wrong for text set every frame.
- The game has no bare "text only" widget class. Either construct a `UTextBlock` with an existing user widget's `WidgetTree` as outer and `UPanelWidget::AddChild` (`Content` 0x00, `ReturnValue` 0x08) it into a canvas the HUD already shows, or create a bare `UUserWidget` and build its tree.
- **Use the HUD canvas for text and UMG only for things the player clicks.**

### Runtime checks

- [ ] Does the BP `ReceiveDrawHUD` hook fire every frame, and does `DrawText` from inside it show?
- [ ] Does F1 (`HideUI`) clear `bShowHUD`, which would hide our text too, or only hide the widgets (`ToggleHudWidgets`)?
- [ ] Canvas drawing happens before Slate, so UMG widgets cover our text. Check that the corners we use are free.
- [ ] Does the base `/Script/Engine.HUD:ReceiveDrawHUD` fire through ProcessEvent on the menu map?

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
| `UGlobalEventSubsystem.OnGamePauseChanged` | native delegate 0x0210 | Signature `(bool bPauseEnabled)`. The broadcaster is unknown, probably `SetPauseMenu` |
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

Hooks the probe logs, with the pause state after each call: `GSS_NewHud:OnEscapeDown`, `GSSPlayerCharacter:OnEscapeClicked` / `EscapeAction` / `SetPauseMenu` / `SetIsInPhotoMode` / `CustomOpenPhotoMode`, `PlayerCharacter_BP_C:OnEscapeClicked`, `GameplayStatics:SetGamePaused` / `SetGlobalTimeDilation`, `PlayerController:Pause`, `IngameMenuContainerWidgetBP_C:ResumeGame`, `IngameMenuOverviewWidgetBP_C:ResumeManualCall` / `Construct`, and `BPC_PhotoMode_C:TogglePauseGame`. It also polls the state every 200 ms, so a pause from native code still shows up.

### Runtime checks

- [ ] Is the ESC pause `SetGamePaused` (pauser set, dilation 1) or time dilation 0?
- [ ] Does `SetGamePaused` fire as a UFunction during `SetPauseMenu`, or is it a direct C++ call?
- [ ] Does photo mode pause, and by which method?
- [ ] With the world unpaused under the menu, do Save, Load and Options still work, and does Resume still close the menu cleanly?
- [ ] Is `bPauseOnLossOfFocus` off? Two windows side by side would otherwise pause the unfocused one.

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
| `NewVar_0` | 0x6B0 | `FSavedSlotStruct` (0xC8). Probably the Continue target |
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

- **Click path:** the inner `UButton` click runs `MainButton_C:BndEvt__Button_0_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature`, which presumably broadcasts `OnClicked`. Enter and gamepad A go through `OnPressedSelect`.
- **`UButton` delegates:** `OnClicked` 0x3C8, `OnPressed` 0x3D8, `OnReleased` 0x3E8, `OnHovered` 0x3F8, `OnUnhovered` 0x408. `IsPressed` `ReturnValue` bool 0x00.

### Save loading

Static reading, to be confirmed by the probe:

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

### Recipe: two extra buttons

1. **Find the overview:** take `MainMenuOverviewWidgetBP_C` after its `Construct` (post observer) and rebuild the buttons each time, because they die with the menu map.
2. **Create, don't clone:** call `WidgetBlueprintLibrary::Create(overview, LoadGameButton.GetClass(), local PC)`. A fresh `MainButton_C` binds its own inner button, and its `OnClicked` dispatcher has no listeners.
   - Cloning with `StaticConstructObject(Template = LoadGameButton)` copies every property, including the `OnClicked` invocation list (the clone would open Load Game) and the `WidgetTree` and `Slot` pointers (shared with the template).
   - If cloning is ever needed, zero `OnClicked` (a `TArray<FScriptDelegate>`, 0x10 at 0x5D8) and `Slot` before use. Create is the safer path.
3. **Label:** write `Text` (0x698) before the widget is added, so `PreConstruct` applies it. Or call `SetupButtonText()`, or `ButtonText.SetText(FText)` (see section 1 for building an FText).
4. **Add:** `UVerticalBox::AddChildToVerticalBox` (`Content` 0x00, `ReturnValue` UVerticalBoxSlot* 0x08).
   - Copy the template slot's `Size` 0x38, `Padding` 0x40, `HorizontalAlignment` 0x58 and `VerticalAlignment` 0x59 with `SetSize`, `SetPadding`, `SetHorizontalAlignment` and `SetVerticalAlignment`.
   - There is no `InsertChildAt` UFunction, so new buttons land after Quit. To put them above Quit, call `RemoveChild(QuitButton)`, add ours, re-add Quit and restore its padding.
5. **Navigation:** mouse clicks work without it. For keyboard and gamepad, call `RebuildNavigation(true)` on the overview, which rebuilds `InteractableUserWidgets` *(the probe checks this)*.
6. **Clicks:** add a post observer on `MainButton_C:BndEvt__Button_0_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature` and on `OnPressedSelect`, and compare `self` with our two widgets. Fallback: poll `IsPressed` on `button.MainButton` each tick and act on the release edge.

### Runtime checks

- [ ] What do Continue and `LoadSlot` call, in order? Does `InitLoadGame` get the slot `uID`?
- [ ] Is `NewVar_0` the Continue target?
- [ ] Do `Create` and `AddChildToVerticalBox` give a styled button with our label? Does `RebuildNavigation` keep keyboard navigation working?
- [ ] Does the hook on the inner click fire for our buttons, and only for them?

## 4. Free keys

The player's `%LOCALAPPDATA%\GSS2\Saved\Config\WindowsNoEditor\Input.ini` lists every action mapping (the axis mappings come from the pak's `DefaultInput.ini`, which hasn't been extracted).

- **Keyboard keys the game binds:** A, B (`ForceCrashButton`), C, E, F, H, I, L, M, P (photo mode), Q, R, T, V, X, Z, Tab (`CircularMenu`), Enter, Escape, Left Shift, Space Bar, F1 (`HideUI`), F7 (`ReportBug`), the mouse buttons and the wheel.
- **Movement:** WASD is almost certainly bound through the axis mappings.
- **Also taken:** F5 and F9 (quick save and load) ignore modifiers. F10 is the Windows menu. Tilde is the UE4SS console (`ConsoleEnablerMod`). UE4SS also uses Ctrl+J, Ctrl+H, Ctrl+O, Ctrl+R and Ctrl+Numpad 7/8/9. F6 and F8 are ours, and CoopProbe uses Ctrl or Shift with F2, F3, F4, F6, F8 and F11.
- **Free:** G, J, K, N, O, U, Y, Caps Lock, Left Alt, Insert, Home, Page Up, Page Down, and plain F2, F3 and F4 (CoopProbe only uses them with Ctrl or Shift). F12 is Steam's default screenshot key.

**Pick: hold `Left Alt`** for the player list, which is the common "show more info" key and has no game binding. If Alt-Tab clashes are a problem, use `U` or `K` instead.

- `RegisterKeyBind` only reports key-down, so holding needs polling.
- **C++:** `GetAsyncKeyState` inside the existing focus check.
- **Engine:** `APlayerController:IsInputKeyDown(FKey)`. `FKey` is `{FName KeyName; TSharedPtr<FKeyDetails>}` (0x18). Key equality only compares the name, so a block with only `KeyName` set and a null pointer works.

## Probe: uispike.lua

`mod/CoopProbe/Scripts/uispike.lua`. It is off by default: set `UI_SPIKE = true` at the top of `main.lua`, or start the game with the environment variable `COOPPROBE_UISPIKE=1`. Lines are tagged `ui` in `probe-<role>.log`.

- **At start:** hooks the native pause functions and the game instance load functions (pre and post, each with the pause state).
- **Any map load:** hooks the Blueprint pause, resume, Continue and `LoadSlot` functions.
- **Menu map:** logs the HUD actors, the overview, the button class, the whole widget tree (class, name, slot class, visibility) and every save slot.
- **Game map:** hooks the HUD draw, draws a test line and a "tag" in front of the player, logs `bPauseOnLossOfFocus` and `bPauseable`, and logs every change of the pause state (200 ms poll).
- **Shift+F3** (main menu): adds Host co-op and Join co-op buttons, calls `RebuildNavigation`, and logs clicks on them.
- **Shift+F8:** dumps the menu again and logs the pause state.

## Sources

- Headers: `research/dumps/build-22000268/CXXHeaderDump/` (files listed at the top).
- Parameter offsets: `research/dumps/build-22000268/UE4SS_ObjectDump.txt`.
- Actor dump: `research/dumps/build-22000268/*-ue4ss_actor_data.csv` (DemoMapka HUD and game mode).
