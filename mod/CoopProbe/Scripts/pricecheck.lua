-- Ctrl+F12: why a fuel price board can't be used. Logs each board's checks and the unlock state of its
-- tags, and every game state, renown popularity and traffic subsystem the field mirror could pick.

local M = {}

local UI_STATES = { [0] = "HIDDEN", [1] = "LOCKED", [2] = "UNLOCKED" }
local STUFF_STATES = { [0] = "LOCKED", [1] = "UNLOCKED" }

local function valid(o)
    return o ~= nil and o.IsValid ~= nil and o:IsValid()
end

local function try(fn)
    local ok, v = pcall(fn)
    if ok then return v end
    return "error: " .. tostring(v)
end

local function tag_name(tag)
    local ok, v = pcall(function() return tag.TagName:ToString() end)
    return ok and v or "?"
end

-- Gameplay unlocks and UI unlocks are kept in two lists with their own enums.
local function unlock_state(am, tag)
    if not valid(am) then return "no ActionManager" end
    local found = "not listed"
    pcall(function()
        am.UnlockableGameplayStuffStates:ForEach(function(_, elem)
            local s = elem:get()
            if tag_name(s.Tag) == tag then found = STUFF_STATES[s.State] or tostring(s.State) end
        end)
        am.UnlockableUIStates:ForEach(function(_, elem)
            local s = elem:get()
            if tag_name(s.Tag) == tag then found = UI_STATES[s.State] or tostring(s.State) end
        end)
    end)
    return found
end

local function local_pawn()
    for _, pc in ipairs(FindAllOf("PlayerController") or {}) do
        if valid(pc) and pc:IsLocalPlayerController() and valid(pc.Pawn) then return pc.Pawn end
    end
    return nil
end

function M.check(log)
    ExecuteInGameThread(function()
        local pawn = local_pawn()
        log("== price board check, pawn %s ==", valid(pawn) and pawn:GetFName():ToString() or "<none>")
        if valid(pawn) then
            log("holding: %s", tostring(try(function()
                local held = pawn:GetHandleActor()
                return valid(held) and held:GetFName():ToString() or "nothing"
            end)))
        end
        -- The field mirror takes the first live object of a class; a second one would be read instead.
        for _, cls in ipairs({ "GSSGameState", "RenownPopularity", "TrafficManagerSubsystem" }) do
            for _, o in ipairs(FindAllOf(cls) or {}) do
                if valid(o) then
                    local extra = cls == "GSSGameState"
                        and string.format(" HappyAmount=%s PopularityLevel=%s", tostring(try(function() return o.HappyAmount end)),
                            tostring(try(function() return o.PopularityLevel end)))
                        or cls == "RenownPopularity"
                        and string.format(" RenownProgress=%s RenownLevel=%s", tostring(try(function() return o.RenownProgress end)),
                            tostring(try(function() return o.RenownLevel end)))
                        or ""
                    log("%s: %s%s", cls, o:GetFullName(), extra)
                end
            end
        end
        for _, b in ipairs(FindAllOf("FuelPriceBoard") or {}) do
            if valid(b) and not b:GetFullName():find("Default__", 1, true) then
                local am = b.ActionManager
                local unlock = tag_name(b.IsPriceBoardUnlockedTag)
                local set_popup = tag_name(b.SetPricePopupActiveTag)
                local reset_popup = tag_name(b.ResetDefaultPricePopupActiveTag)
                log("%s: IsInteractable=%s CanBeInteractable=%s minigame=%s popup=%s type=%s",
                    b:GetFName():ToString(),
                    tostring(try(function() return b:IsInteractable() end)),
                    tostring(try(function() return b:CanBeInteractable(pawn, b.StaticMesh) end)),
                    tostring(b.bMinigameActive), tostring(b.bConfirmationPopupActive), tostring(b.InteractionType))
                log("  ActionManager %s; %s=%s %s=%s %s=%s", valid(am) and "set" or "missing",
                    unlock, unlock_state(am, unlock), set_popup, unlock_state(am, set_popup),
                    reset_popup, unlock_state(am, reset_popup))
            end
        end
    end)
end

return M
