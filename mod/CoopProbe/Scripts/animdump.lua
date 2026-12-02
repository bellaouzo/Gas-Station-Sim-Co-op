-- One-shot dump (Shift+F6) of every bool and number on the body animation instance of each customer
-- sitting in a car, plus its movement state. Press it in both windows and diff the two logs.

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

local function plain(v)
    local t = type(v)
    if t == "boolean" then return v and "1" or "0" end
    if t == "number" then return string.format("%.3f", v) end
    return nil
end

local function dump_object(obj, label, log)
    local cls = try(function() return obj:GetClass() end)
    local parts = {}
    local ok, err = pcall(function()
        cls:ForEachProperty(function(prop)
            local name = prop:GetFName():ToString()
            local value = plain(try(function() return obj[name] end))
            if value then table.insert(parts, name .. "=" .. value) end
        end)
    end)
    if not ok then
        log("anim dump %s: can't list properties (%s)", label, tostring(err))
        return
    end
    table.sort(parts)
    log("anim dump %s %s: %s", label, short(cls), table.concat(parts, " "))
end

function M.dump(log)
    local count = 0
    for _, pawn in ipairs(FindAllOf("AIHumanBase_BP_C") or {}) do
        if valid(pawn) and valid(try(function() return pawn:GetAttachParentActor() end)) then
            local name = short(pawn):gsub("_C_%d+$", "")
            local mesh = try(function() return pawn.Mesh end)
            local anim = valid(mesh) and try(function() return mesh:GetAnimInstance() end) or nil
            local movement = try(function() return pawn.CharacterMovement end)
            local v = try(function() return pawn:GetVelocity() end)
            log("anim dump %s: movementMode=%s velocity=%s", name,
                tostring(valid(movement) and try(function() return movement.MovementMode end)),
                v and string.format("(%.0f, %.0f, %.0f)", v.X, v.Y, v.Z) or "?")
            if valid(anim) then dump_object(anim, name, log) end
            count = count + 1
        end
    end
    log("anim dump: %d seated customers", count)
end

return M
