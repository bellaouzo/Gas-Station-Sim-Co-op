-- Customers getting in and out of cars (docs/systems/customers.md): Shift+F4 toggles a log, every
-- 0.1 s, of each customer whose in-car state changed. Run it in both windows to compare host and client.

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

local function flag(v)
    if v == nil then return "?" end
    return v and "1" or "0"
end

-- A bool property of obj, or nil when obj or the property is missing (false must stay false).
local function prop(obj, name)
    if not valid(obj) then return nil end
    return try(function() return obj[name] end)
end

local function state(pawn)
    local mesh = try(function() return pawn.Mesh end)
    local anim = valid(mesh) and try(function() return mesh:GetAnimInstance() end) or nil
    local montage = valid(anim) and try(function() return anim:GetCurrentActiveMontage() end) or nil
    return string.format("hidden=%s visible=%s attach=%s Vehicle=%s Ground=%s entered=%s montage=%s",
        flag(try(function() return pawn.bHidden end)),
        flag(valid(mesh) and try(function() return mesh:IsVisible() end)),
        short(try(function() return pawn:GetAttachParentActor() end)),
        flag(prop(anim, "Vehicle")),
        flag(prop(anim, "Ground")),
        flag(prop(anim, "bCarEnterFinished")),
        short(montage))
end

local last = {}

local function scan(log)
    for _, pawn in ipairs(FindAllOf("AIHumanBase_BP_C") or {}) do
        if valid(pawn) then
            local key = pawn:GetAddress()
            local s = state(pawn)
            local p = try(function() return pawn:K2_GetActorLocation() end)
            local pos = p and string.format("(%.0f, %.0f, %.0f)", p.X, p.Y, p.Z) or "?"
            -- Seated customers also log moves of 10 cm or more, to catch jumps.
            local seated = valid(try(function() return pawn:GetAttachParentActor() end))
            local key_state = seated and p and (s .. string.format(" %d,%d,%d", p.X // 10, p.Y // 10, p.Z // 10)) or s
            if last[key] ~= key_state then
                last[key] = key_state
                log("car watch %s: %s pos=%s", short(pawn), s, pos)
            end
        end
    end
end

local watching = false
local generation = 0

function M.toggle(log)
    watching = not watching
    generation = generation + 1
    local mine = generation
    last = {}
    log("car watch %s", watching and "ON (changes every 0.1 s)" or "OFF")
    if not watching then return end
    LoopAsync(100, function()
        if generation ~= mine then return true end
        ExecuteInGameThread(function()
            local ok, err = pcall(scan, log)
            if not ok then log("car watch failed: %s", tostring(err)) end
        end)
        return false
    end)
end

return M
