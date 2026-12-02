-- Live reads for the open questions in docs/systems. Ctrl+F4 snapshot (and names-<role>.txt),
-- Ctrl+F6 log changes while you act, Ctrl+F8 move the clock 3 hours and watch what follows.
-- (Not Ctrl+F7: the game's ReportBug action is F7 and ignores modifiers.)

local M = {}

local MOD_DIRS = { "ue4ss/Mods/CoopProbe/", "Mods/CoopProbe/" }

local function valid(o)
    return o ~= nil and o.IsValid ~= nil and o:IsValid()
end

local function try(fn, ...)
    local ok, v = pcall(fn, ...)
    if ok then return v end
    return nil
end

local function name(o)
    return valid(o) and (try(function() return o:GetFullName() end) or "?") or "<none>"
end

local function instances(class)
    local out = {}
    for _, o in ipairs(FindAllOf(class) or {}) do
        if valid(o) and not name(o):find("Default__", 1, true) then table.insert(out, o) end
    end
    return out
end

local function outer_chain(o)
    local parts = {}
    local cur = try(function() return o:GetOuter() end)
    while valid(cur) and #parts < 6 do
        table.insert(parts, name(cur))
        cur = try(function() return cur:GetOuter() end)
    end
    return table.concat(parts, " <- ")
end

local function slot_total(inv)
    if not valid(inv) then return nil end
    local total = 0
    local ok = pcall(function()
        inv.Slots:ForEach(function(_, elem) total = total + elem:get().QuantityItem end)
    end)
    return ok and total or nil
end

local function num(v, fmt)
    return v ~= nil and string.format(fmt or "%.2f", v) or "?"
end

local function local_player_state()
    for _, pc in ipairs(FindAllOf("PlayerController") or {}) do
        if valid(pc) and try(function() return pc:IsLocalPlayerController() end) then
            return try(function() return pc.PlayerState end)
        end
    end
    return nil
end

local function wallet()
    local ps = local_player_state()
    if not valid(ps) then return nil end
    local inv = try(function() return ps.ItemInventory end)
    return {
        state = ps,
        inv = inv,
        get = try(function() return ps:GetMoney() end),
        field = valid(inv) and try(function() return inv.money end) or nil,
    }
end

local function clock()
    local gs = FindFirstOf("GSSGameState")
    local sky = FindFirstOf("Ultra_Dynamic_Sky_BP_C")
    local widget = instances("Time_Widget_C")[1]
    local t = valid(gs) and try(function() return gs.TimeStruct end) or nil
    return {
        state = gs,
        days = t and try(function() return t.Days end),
        hours = t and try(function() return t.Hours end),
        minutes = t and try(function() return t.Minutes end),
        tod = t and try(function() return t.TimeOfDay end),
        sky = valid(sky) and try(function() return sky["Time of Day"] end) or nil,
        sky_internal = valid(sky) and try(function() return sky["Internal Time of Day"] end) or nil,
        sky_animate = valid(sky) and try(function() return sky["Animate Time of Day"] end) or nil,
        widget = valid(widget) and try(function()
            return widget.HOUERS:GetText():ToString() .. ":" .. widget.Minutes:GetText():ToString()
        end) or nil,
    }
end

local function clock_text(c)
    return string.format("TimeStruct day %s %s:%s TimeOfDay=%s | sky Time of Day=%s internal=%s animate=%s | HUD %s",
        num(c.days, "%d"), num(c.hours, "%02d"), num(c.minutes, "%02d"), num(c.tod, "%.3f"),
        num(c.sky), num(c.sky_internal), tostring(c.sky_animate), c.widget or "?")
end

-- Everything the watch compares, as key -> text.
local function values()
    local out = {}
    local w = wallet()
    if w then
        out["wallet GetMoney"] = num(w.get)
        out["wallet ItemInventory.money"] = num(w.field)
    end
    for _, bin in ipairs(instances("TrashBin")) do
        out["bin " .. bin:GetFName():ToString() .. " CurrentCapacity"] =
            num(try(function() return bin.CurrentCapacity end), "%.3f")
    end
    for _, shelf in ipairs(instances("Shelf")) do
        local key = "shelf " .. shelf:GetFName():ToString()
        out[key .. " Products"] = num(try(function() return shelf.Products:GetArrayNum() end), "%d")
        out[key .. " ItemInventory"] = num(slot_total(try(function() return shelf.ItemInventory end)), "%d")
    end
    for _, rack in ipairs(instances("MagazineShelf_C")) do
        local inv = try(function() return rack.Inventory end)
        if valid(inv) then out["warehouse " .. inv:GetFName():ToString()] = num(slot_total(inv), "%d") end
    end
    local c = clock()
    out["clock hour"] = string.format("day %s %s:xx, sky %s", num(c.days, "%d"), num(c.hours, "%02d"),
        c.sky and string.format("%d", math.floor(c.sky / 100)) or "?")
    return out
end

local function write_names(role, log)
    local names = {}
    for _, a in ipairs(FindAllOf("Actor") or {}) do
        if valid(a) then table.insert(names, name(a)) end
    end
    table.sort(names)
    for _, dir in ipairs(MOD_DIRS) do
        local f = io.open(dir .. "names-" .. role .. ".txt", "w")
        if f then
            f:write(table.concat(names, "\n"), "\n")
            f:close()
            log("wrote %d actor names to %snames-%s.txt", #names, dir, role)
            return
        end
    end
    log("could not write names-%s.txt", role)
end

function M.snapshot(role, log)
    log("== snapshot ==")
    for _, rack in ipairs(instances("MagazineShelf_C")) do
        local inv = try(function() return rack.Inventory end)
        log("warehouse rack %s -> Inventory %s, outer: %s", rack:GetFName():ToString(), name(inv), outer_chain(inv))
    end
    local w = wallet()
    if w then
        log("wallet: GetMoney=%s ItemInventory.money=%s (%s, outer: %s)", num(w.get), num(w.field), name(w.inv),
            outer_chain(w.inv))
    else
        log("wallet: no local player state")
    end
    for _, bin in ipairs(instances("TrashBin")) do
        log("bin %s CurrentCapacity=%s MaxCapacity=%s", name(bin), num(try(function() return bin.CurrentCapacity end), "%.3f"),
            num(try(function() return bin.MaxCapacity end), "%.3f"))
    end
    local shelves = instances("Shelf")
    log("%d shelves (counts are in the watch output)", #shelves)
    log("clock: %s", clock_text(clock()))
    write_names(role, log)
end

local watching = false
local generation = 0
local last = {}

local function diff(log)
    local now = values()
    for k, v in pairs(now) do
        if last[k] ~= nil and last[k] ~= v then log("  %s: %s -> %s", k, last[k], v) end
    end
    last = now
end

function M.toggle_watch(log)
    watching = not watching
    generation = generation + 1
    local mine = generation
    last = values()
    local count = 0
    for _ in pairs(last) do count = count + 1 end
    log("watch %s (%d values)", watching and "ON" or "OFF", count)
    if not watching then return end
    LoopAsync(200, function()
        if generation ~= mine then return true end
        ExecuteInGameThread(function()
            local ok, err = pcall(diff, log)
            if not ok then log("watch failed: %s", tostring(err)) end
        end)
        return false
    end)
end

local widget_hooked = false
local widget_log_until = 0

local function hook_widget(log)
    if widget_hooked then return end
    widget_hooked = true
    local ok, err = pcall(RegisterHook, "/Game/UI/Status_Widgets/Time_Widget.Time_Widget_C:TimeUpdated", function(_, t)
        if os.time() < widget_log_until then
            log("  Time_Widget_C:TimeUpdated fired (Hours=%s)", tostring(try(function() return t:get().Hours end)))
        end
    end)
    log("hook Time_Widget_C:TimeUpdated: %s", ok and "ok" or ("FAILED " .. tostring(err)))
end

function M.time_test(log)
    local c = clock()
    if not valid(c.state) or c.hours == nil then log("time test: no GSSGameState.TimeStruct"); return end
    hook_widget(log)
    -- Stay inside the same day so no midnight logic runs. TimeOfDay is minutes since midnight and
    -- Hours is rebuilt from it, so both move together.
    local shift = c.hours < 20 and 3 or -3
    local target = c.hours + shift
    log("time test: before  %s", clock_text(c))
    c.state.TimeStruct = { Minutes = c.minutes, Hours = target, Days = c.days, TimeOfDay = c.tod + shift * 60 }
    widget_log_until = os.time() + 5
    log("time test: wrote Hours=%d TimeOfDay=%.3f", target, c.tod + shift * 60)
    log("time test: now     %s", clock_text(clock()))
    for _, ms in ipairs({ 1000, 5000 }) do
        ExecuteWithDelay(ms, function()
            ExecuteInGameThread(function()
                log("time test: +%ds    %s", ms // 1000, clock_text(clock()))
            end)
        end)
    end
end

return M
