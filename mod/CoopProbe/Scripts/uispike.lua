-- UI spike (docs/systems/ui.md). Logs the pause path and pause state while the ESC menu opens and
-- closes, dumps the main menu widget tree and logs the save loading calls, draws text from the game
-- HUD, and Shift+F3 adds two test buttons to the main menu. main.lua loads it only when enabled.

local M = {}

local MENU_DIR = "/MenuSystemPro/Blueprints/UI/Menus/"
local OVERVIEW = MENU_DIR .. "Main/MainMenuOverviewWidgetBP.MainMenuOverviewWidgetBP_C"
local MAIN_BUTTON = "/MenuSystemPro/Blueprints/UI/Widgets/MainButton.MainButton_C"
local NEW_HUD = "/Game/NewUI/GSS_NewHUD_BP.GSS_NewHUD_BP_C"
local FONT = "/Engine/EngineFonts/Roboto.Roboto"

local NATIVE_PAUSE_HOOKS = {
    "/Script/GSS2.GSS_NewHud:OnEscapeDown",
    "/Script/GSS2.GSSPlayerCharacter:OnEscapeClicked",
    "/Script/GSS2.GSSPlayerCharacter:EscapeAction",
    "/Script/GSS2.GSSPlayerCharacter:SetPauseMenu",
    "/Script/GSS2.GSSPlayerCharacter:SetIsInPhotoMode",
    "/Script/GSS2.GSSPlayerCharacter:CustomOpenPhotoMode",
    "/Script/GSS2.GSSPlayerCharacter:SetHudVisibilityWithOptions",
    "/Script/GSS2.GSS_NewHud:ToggleHudWidgets",
    "/Script/Engine.GameplayStatics:SetGamePaused",
    "/Script/Engine.GameplayStatics:SetGlobalTimeDilation",
    "/Script/Engine.PlayerController:Pause",
}

-- BP functions only exist once their class is loaded, so these are hooked after a map load.
local BP_HOOKS = {
    "/Game/Blueprints/PlayerCharacter_BP.PlayerCharacter_BP_C:OnEscapeClicked",
    MENU_DIR .. "Ingame/IngameMenuContainerWidgetBP.IngameMenuContainerWidgetBP_C:ResumeGame",
    MENU_DIR .. "Ingame/IngameMenuOverviewWidgetBP.IngameMenuOverviewWidgetBP_C:ResumeManualCall",
    MENU_DIR .. "Ingame/IngameMenuOverviewWidgetBP.IngameMenuOverviewWidgetBP_C:Construct",
    "/Game/AdvancedPhotoMode/Blueprints/BPC_PhotoMode.BPC_PhotoMode_C:TogglePauseGame",
    OVERVIEW .. ":UpdateContinueButton",
    OVERVIEW .. ":ToggleContinueButton",
    OVERVIEW .. ":BndEvt__ContinueButton_K2Node_ComponentBoundEvent_1_OnClicked__DelegateSignature",
    OVERVIEW .. ":BndEvt__LoadGameButton_K2Node_ComponentBoundEvent_5_OnClicked__DelegateSignature",
    "/Game/UI/WBP_SaveSlot.WBP_SaveSlot_C:LoadSlot",
}

local LOAD_HOOKS = {
    "/Script/GSS2.GSSGameInstance:InitLoadGame",
    "/Script/GSS2.GSSGameInstance:StartLoadingGame",
    "/Script/GSS2.GSSGameInstance:ShowLoadScreen",
    "/Script/GSS2.GSSGameInstance:GetLastSaveGame",
    "/Script/GSS2.GSSGameInstance:GetPathToLatestSave",
    "/Script/GSS2.GSSGameInstance:LoadGameState",
    "/Script/GSS2.GSSGameInstance:FinishLoadingGame",
}

local log = function() end
local hooked = {}

local function valid(o)
    return o ~= nil and o.IsValid ~= nil and o:IsValid()
end

local function try(fn)
    local ok, v = pcall(fn)
    if ok then return v end
    return nil
end

local function short(o)
    return valid(o) and (try(function() return o:GetFName():ToString() end) or "?") or "-"
end

local function class_of(o)
    return valid(o) and (try(function() return o:GetClass():GetFName():ToString() end) or "?") or "-"
end

local function local_pc()
    for _, pc in ipairs(FindAllOf("PlayerController") or {}) do
        if valid(pc) and try(function() return pc:IsLocalPlayerController() end) then return pc end
    end
    return nil
end

local function statics()
    local o = StaticFindObject("/Script/Engine.Default__GameplayStatics")
    return valid(o) and o or nil
end

function M.pause_state()
    local pc, gs = local_pc(), statics()
    if not pc or not gs then return "no controller" end
    local world = pc:GetWorld()
    local ws = try(function() return world.PersistentLevel.WorldSettings end)
    local pawn = try(function() return pc.Pawn end)
    return string.format("paused=%s dilation=%s pauser=%s pauseMenu=%s",
        tostring(try(function() return gs:IsGamePaused(world) end)),
        tostring(try(function() return gs:GetGlobalTimeDilation(world) end)),
        valid(ws) and short(try(function() return ws.PauserPlayerState end)) or "?",
        valid(pawn) and short(try(function() return pawn:GetPauseMenu() end)) or "?")
end

local function hook(path, describe)
    if hooked[path] then return end
    local function report(when, self, ...)
        local args = { ... }
        local extra = describe and try(function() return describe(self, table.unpack(args)) end) or ""
        log("ui %s %s self=%s %s | %s", when, path:match("[^%.]+$"), short(try(function() return self:get() end)),
            extra or "", M.pause_state())
    end
    local ok, err
    if path:sub(1, 8) == "/Script/" then
        ok, err = pcall(RegisterHook, path, function(...) report("pre ", ...) end,
            function(...) report("post", ...) end)
    else
        ok, err = pcall(RegisterHook, path, function(...) report("post", ...) end)
    end
    hooked[path] = ok
    log("ui hook %s: %s", path, ok and "ok" or ("FAILED " .. tostring(err)))
end

local function first_param(_, p)
    local v = p:get()
    return "arg=" .. (type(v) == "userdata" and (try(function() return v:ToString() end) or short(v)) or tostring(v))
end

-- The menu blueprint's WidgetTree holds a template overview with no buttons; only the live one has them.
local function live_overview()
    for _, ov in ipairs(FindAllOf("MainMenuOverviewWidgetBP_C") or {}) do
        if valid(ov) and valid(try(function() return ov.LoadGameButton end)) then return ov end
    end
    return nil
end

local function slot_struct(s)
    return string.format("uID=%s slot=%s map=%s level=%s name=%s", try(function() return s.uID:ToString() end),
        tostring(try(function() return s.IndexSlot end)), try(function() return s.GameMapName:ToString() end),
        try(function() return s.LevelName:ToString() end), try(function() return s.SaveSlotName:ToString() end))
end

function M.log_saves()
    local ov = live_overview()
    if valid(ov) then
        log("ui continue target (NewVar_0): %s canLoad=%s", slot_struct(ov.NewVar_0), tostring(ov.bCanBeLoaded))
    end
    local gi = FindFirstOf("GSSGameInstance")
    local slots = valid(gi) and try(function() return gi.SaveSlots.SavedSlotStruct end)
    if not slots then log("ui no GSSGameInstance.SaveSlots"); return end
    for i = 1, slots:GetArrayNum() do log("ui save %d: %s", i, slot_struct(slots[i])) end
end

local function is_a(o, path)
    local cls = StaticFindObject(path)
    return valid(cls) and try(function() return o:IsA(cls) end) == true
end

local function dump_widget(w, depth, budget)
    if budget.n <= 0 or not valid(w) then return end
    budget.n = budget.n - 1
    log("ui tree %s%s %s slot=%s vis=%s", string.rep("  ", depth), class_of(w), short(w),
        class_of(try(function() return w.Slot end)), tostring(try(function() return w:GetVisibility() end)))
    if depth >= 7 then return end
    if is_a(w, "/Script/UMG.PanelWidget") then
        for i = 0, (try(function() return w:GetChildrenCount() end) or 0) - 1 do
            dump_widget(try(function() return w:GetChildAt(i) end), depth + 1, budget)
        end
    elseif is_a(w, "/Script/UMG.UserWidget") then
        dump_widget(try(function() return w.WidgetTree.RootWidget end), depth + 1, budget)
    end
end

function M.dump_menu()
    for _, hud in ipairs(FindAllOf("HUD") or {}) do log("ui HUD on this map: %s", hud:GetFullName()) end
    local ov = live_overview()
    if not valid(ov) then log("ui no MainMenuOverviewWidgetBP_C"); return end
    log("ui overview %s, button class %s, box %s", ov:GetFullName(), class_of(ov.LoadGameButton),
        class_of(ov.MainButtonsVerticalBox))
    log("ui LoadGameButton inner: MainButton=%s ButtonText=%s Text='%s'", class_of(ov.LoadGameButton.MainButton),
        class_of(ov.LoadGameButton.ButtonText), try(function() return ov.LoadGameButton.Text:ToString() end))
    dump_widget(ov, 0, { n = 250 })
    M.log_saves()
end

local draw = { bp = 0, native = 0, font = nil }

local function on_draw_hud(self, sizeX, sizeY)
    draw.bp = draw.bp + 1
    local hud = self:get()
    if draw.bp == 1 or draw.bp % 1800 == 0 then
        log("ui GSS_NewHUD_BP ReceiveDrawHUD #%d size=%sx%s showHUD=%s", draw.bp, tostring(sizeX:get()),
            tostring(sizeY:get()), tostring(try(function() return hud.bShowHUD end)))
    end
    if not valid(draw.font) then draw.font = StaticFindObject(FONT) end
    hud:DrawRect({ R = 0, G = 0, B = 0, A = 0.5 }, 30, 190, 260, 40)
    hud:DrawText("CoopProbe UI spike", { R = 1, G = 1, B = 1, A = 1 }, 40, 200, draw.font, 1.2, false)
    local pawn = try(function() return hud:GetOwningPawn() end)
    if valid(pawn) then
        local p = pawn:K2_GetActorLocation()
        local s = hud:Project({ X = p.X + 300, Y = p.Y, Z = p.Z + 100 })
        if s and s.Z > 0 then hud:DrawText("tag", { R = 1, G = 1, B = 0, A = 1 }, s.X, s.Y, draw.font, 1, false) end
    end
end

local function hook_draw()
    if hooked.draw then return end
    hooked.draw = true
    local ok, err = pcall(RegisterHook, NEW_HUD .. ":ReceiveDrawHUD", function(self, x, y)
        local fine, e = pcall(on_draw_hud, self, x, y)
        if not fine and draw.bp < 5 then log("ui draw failed: %s", tostring(e)) end
    end)
    log("ui hook %s:ReceiveDrawHUD: %s", NEW_HUD, ok and "ok" or ("FAILED " .. tostring(err)))
    ok, err = pcall(RegisterHook, "/Script/Engine.HUD:ReceiveDrawHUD", function()
        draw.native = draw.native + 1
        if draw.native == 1 then log("ui native HUD:ReceiveDrawHUD hook fired") end
    end)
    log("ui hook /Script/Engine.HUD:ReceiveDrawHUD: %s", ok and "ok" or ("FAILED " .. tostring(err)))
end

local watch_gen = 0
local function watch_pause()
    watch_gen = watch_gen + 1
    local mine, last = watch_gen, nil
    LoopAsync(200, function()
        if watch_gen ~= mine then return true end
        ExecuteInGameThread(function()
            local s = M.pause_state()
            if s ~= last then last = s; log("ui pause state: %s", s) end
        end)
        return false
    end)
end

local injected = {}

local function make_button(ov, label, pc)
    local wbl = StaticFindObject("/Script/UMG.Default__WidgetBlueprintLibrary")
    local btn = wbl:Create(ov, ov.LoadGameButton:GetClass(), pc)
    if not valid(btn) then log("ui Create returned nothing for %s", label); return nil end
    btn.Text = FText(label)
    try(function() btn:SetupButtonText() end)
    try(function() btn.ButtonText:SetText(FText(label)) end)
    local slot = ov.MainButtonsVerticalBox:AddChildToVerticalBox(btn)
    local tslot = ov.LoadGameButton.Slot
    try(function() slot:SetPadding(tslot.Padding) end)
    try(function() slot:SetHorizontalAlignment(tslot.HorizontalAlignment) end)
    log("ui added %s (%s) slot=%s", label, btn:GetFullName(), class_of(slot))
    return btn
end

function M.add_menu_buttons()
    local ov = live_overview()
    if not valid(ov) then log("ui Shift+F3: not on the main menu"); return end
    local pc = local_pc()
    injected = {}
    for _, label in ipairs({ "Host co-op", "Join co-op" }) do
        local b = make_button(ov, label, pc)
        if b then injected[b:GetAddress()] = { label = label, btn = b } end
    end
    log("ui box now has %d children", ov.MainButtonsVerticalBox:GetChildrenCount())
    local ok, err = pcall(function() ov:RebuildNavigation(true) end)
    log("ui RebuildNavigation: %s", ok and "ok" or tostring(err))
end

local function on_button_event(name)
    return function(self)
        local b = try(function() return self:get() end)
        local hit = valid(b) and injected[b:GetAddress()]
        if hit then
            log("ui CLICK %s via %s", hit.label, name)
        else
            log("ui MainButton_C %s on %s", name:sub(1, 20), short(b))
        end
    end
end

local function hook_buttons()
    for _, fn in ipairs({ "BndEvt__Button_0_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature",
                          "OnPressedSelect" }) do
        if not hooked[fn] then
            local ok, err = pcall(RegisterHook, MAIN_BUTTON .. ":" .. fn, on_button_event(fn))
            hooked[fn] = ok
            log("ui hook MainButton_C:%s: %s", fn, ok and "ok" or ("FAILED " .. tostring(err)))
        end
    end
end

function M.start(logger)
    log = logger
    for _, path in ipairs(NATIVE_PAUSE_HOOKS) do hook(path, first_param) end
    for _, path in ipairs(LOAD_HOOKS) do hook(path, first_param) end
    log("ui spike on. Shift+F3 adds two main menu buttons, Shift+F8 dumps the menu and pause state")
end

function M.on_map_loaded(mapPath)
    for _, path in ipairs(BP_HOOKS) do hook(path, path:find("Toggle") and first_param or nil) end
    if mapPath:find("Menu") then
        hook_buttons()
        M.dump_menu()
    else
        hook_draw()
        local eng, gm = FindFirstOf("GameEngine"), FindFirstOf("GameModeBase")
        log("ui bPauseOnLossOfFocus=%s gamemode.bPauseable=%s",
            tostring(try(function() return eng.bPauseOnLossOfFocus end)),
            tostring(try(function() return gm.bPauseable end)))
        watch_pause()
    end
end

return M
