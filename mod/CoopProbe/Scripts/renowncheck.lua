-- Popularity HUD refresh check (docs/systems/money.md). With COOPPROBE_RENOWNCHECK=1 it runs once in a
-- loaded game: it lowers RenownProgress by 2 the way the field mirror writes it, redraws the HUD the way
-- the mod does (GSSGameState:UpdateHappyAngry(0)), then plays the minus and plus animations directly, and
-- logs what the widgets got. The value is put back at the end. Steps are 4 s apart for screenshots.
-- A number instead of 1 waits that many seconds first (time for a client to join). "watch" only logs
-- the HUD every 2 s for 90 s, for the client side of a two-player check.

local M = {}

local WIDGET = "/Game/UI/Status_Widgets/Happy_Widget.Happy_Widget_C"
local ANIM = "/Game/UI/WBP_Hud_Popularity_Anim.WBP_Hud_Popularity_Anim_C"
local STEP_MS = 4000

local started = false
local hooked = false

local function valid(o)
    return o ~= nil and o.IsValid ~= nil and o:IsValid()
end

local function live(cls)
    for _, o in ipairs(FindAllOf(cls) or {}) do
        if valid(o) and not o:GetFullName():find("Default__", 1, true) then return o end
    end
    return nil
end

local function try(fn)
    local ok, v = pcall(fn)
    if ok then return tostring(v) end
    return "error: " .. tostring(v)
end

local function arg(p)
    local ok, v = pcall(function() return p:get() end)
    return ok and tostring(v) or "?"
end

local function state(log, label)
    local r = live("RenownPopularity")
    local w = live("Happy_Widget_C")
    log("[renown] %s: progress=%s level=%s lowercap=%s uppercap=%s levelcap=%s | text=%s level text=%s local=%s localmin=%s",
        label,
        try(function() return r.RenownProgress end), try(function() return r.RenownLevel end),
        try(function() return r.RenownProgressLowerCap end), try(function() return r.RenownProgressUpperCap end),
        try(function() return r.RenownLevelCap end),
        try(function() return w.HappyPercentTXT:GetText():ToString() end),
        try(function() return w.popualrity:GetText():ToString() end),
        try(function() return w.LocalHappyAmmount end), try(function() return w.LocalHappyMinimal end))
end

local function hook(log)
    if hooked then return end
    hooked = true
    local ok, err = pcall(RegisterHook, WIDGET .. ":OnHappyAngryUpdated",
        function(_, count, min, max, happy, level)
            log("[renown]   widget OnHappyAngryUpdated(count=%s, min=%s, max=%s, happy=%s, level=%s)",
                arg(count), arg(min), arg(max), arg(happy), arg(level))
        end)
    if not ok then log("[renown] hook OnHappyAngryUpdated failed: %s", tostring(err)) end
    ok, err = pcall(RegisterHook, WIDGET .. ":UpdateHappyAngry", function(_, cur, min, max, level)
        log("[renown]   widget UpdateHappyAngry(cur=%s, min=%s, max=%s, level=%s)", arg(cur), arg(min), arg(max),
            arg(level))
    end)
    if not ok then log("[renown] hook UpdateHappyAngry failed: %s", tostring(err)) end
    for _, name in ipairs({ "PlayMinusAnimation", "PlayPlusAnimation" }) do
        ok, err = pcall(RegisterHook, ANIM .. ":" .. name, function() log("[renown]   anim %s", name) end)
        if not ok then log("[renown] hook %s failed: %s", name, tostring(err)) end
    end
end

local function anim_widget()
    return live("Happy_Widget_C").AnimationWidget
end

-- Plays an animation a few times in a row, so a screenshot taken during the step catches it.
local function repeat_anim(name, times)
    if times <= 0 then return end
    ExecuteInGameThread(function() pcall(function() anim_widget()[name](anim_widget()) end) end)
    ExecuteWithDelay(700, function() repeat_anim(name, times - 1) end)
end

local function run_steps(log, steps, i)
    if i > #steps then
        log("[renown] done")
        return
    end
    ExecuteWithDelay(STEP_MS, function()
        ExecuteInGameThread(function()
            local s = steps[i]
            log("[renown] step %d: %s", i, s.name)
            local ok, err = pcall(s.fn)
            if not ok then log("[renown]   error: %s", tostring(err)) end
            state(log, "after step " .. i)
            run_steps(log, steps, i + 1)
        end)
    end)
end

local function start(log)
    local r = live("RenownPopularity")
    local w = live("Happy_Widget_C")
    local gs = live("GSSGameState")
    local sub = live("RenownSubsystem")
    if not (valid(r) and valid(w) and valid(gs)) then return false end
    started = true
    hook(log)
    state(log, "start")
    local original = r.RenownProgress
    local lowered = original - 2
    local function write(v) live("RenownPopularity").RenownProgress = v end
    local function redraw() live("GSSGameState"):UpdateHappyAngry(0, nil, 0, "") end
    local steps = {
        { name = "mirror path: write lowered, then GSSGameState:UpdateHappyAngry(0)",
          fn = function() write(lowered); redraw() end },
        { name = "real loss: GSSGameState:UpdateHappyAngry(-1, nil, 0, '')",
          fn = function() live("GSSGameState"):UpdateHappyAngry(-1, nil, 0, "") end },
        { name = "real gain: GSSGameState:UpdateHappyAngry(1, nil, 0, '')",
          fn = function() live("GSSGameState"):UpdateHappyAngry(1, nil, 0, "") end },
        { name = "restore: write original, UpdateHappyAngry(0)", fn = function() write(original); redraw() end },
        { name = "AnimationWidget:PlayPlusAnimation(), 5 times", fn = function() repeat_anim("PlayPlusAnimation", 5) end },
    }
    run_steps(log, steps, 1)
    return true
end

local mode = nil
pcall(function() mode = os.getenv("COOPPROBE_RENOWNCHECK") end)

function M.enabled()
    return mode ~= nil and mode ~= "" and mode ~= "0"
end

local function watch(log, left)
    if left <= 0 then
        log("[renown] watch done")
        return
    end
    ExecuteWithDelay(2000, function()
        ExecuteInGameThread(function()
            pcall(state, log, "watch")
            watch(log, left - 1)
        end)
    end)
end

-- Called after every map load; waits for the HUD widget, then runs once.
function M.on_map_loaded(log)
    if started then return end
    if mode == "watch" then
        if not live("Happy_Widget_C") then return end
        started = true
        hook(log)
        watch(log, 45)
        return
    end
    local delay_ms = (tonumber(mode) or 1) > 1 and tonumber(mode) * 1000 or 3000
    local tries = 0
    local function attempt()
        ExecuteInGameThread(function()
            if started then return end
            tries = tries + 1
            local ok, res = pcall(start, log)
            if not ok then log("[renown] start failed: %s", tostring(res)); started = true; return end
            if not res and tries < 20 then ExecuteWithDelay(1000, attempt) end
        end)
    end
    ExecuteWithDelay(delay_ms, attempt)
end

return M
