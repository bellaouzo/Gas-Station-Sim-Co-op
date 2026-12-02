-- Customer patience (docs/systems/customers.md): Shift+F2 toggles a log, every 2 s, of each customer's
-- active task and its timers, plus each task class's defaults the first time it shows up.

local M = {}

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

local function num(v)
    return type(v) == "number" and string.format("%.2f", v) or "?"
end

local function timers(t)
    return string.format("WaitTime=%s LeftTime=%s TimeToAutoFInishTask=%s AcceptableRadious=%s",
        num(try(function() return t.WaitTime end)), num(try(function() return t.LeftTime end)),
        num(try(function() return t.TimeToAutoFInishTask end)), num(try(function() return t.AcceptableRadious end)))
end

local seen_classes = {}

local function log_defaults(task, log)
    local cls = try(function() return task:GetClass() end)
    local name = short(cls)
    if not valid(cls) or seen_classes[name] then return end
    seen_classes[name] = true
    local cdo = try(function() return cls:GetCDO() end)
    log("patience defaults %s: %s", name, valid(cdo) and timers(cdo) or "(no default object)")
end

local function is_active(task)
    local owner = try(function() return task.AICharacterBase end)
    local active = valid(owner) and try(function() return owner.CurrentActiveTask end) or nil
    return valid(active) and active:GetAddress() == task:GetAddress(), owner
end

local function dump(log)
    local count = 0
    for _, task in ipairs(FindAllOf("TaskBase") or {}) do
        if valid(task) then
            local active, owner = is_active(task)
            if active then
                log_defaults(task, log)
                log("  %s on %s: %s TaskResult=%s", short(task:GetClass()), short(owner), timers(task),
                    tostring(try(function() return task.TaskResult end)))
                count = count + 1
            end
        end
    end
    log("patience: %d customers with an active task", count)
end

local watching = false
local generation = 0

function M.toggle(log)
    watching = not watching
    generation = generation + 1
    local mine = generation
    log("patience log %s", watching and "ON (every 2 s)" or "OFF")
    if not watching then return end
    dump(log)
    LoopAsync(2000, function()
        if generation ~= mine then return true end
        ExecuteInGameThread(function()
            local ok, err = pcall(dump, log)
            if not ok then log("patience log failed: %s", tostring(err)) end
        end)
        return false
    end)
end

return M
