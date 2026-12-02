-- The listen-server spike: Ctrl+F11 arms hosting (the next save opens with ?listen), Shift+F11 joins
-- JOIN_ADDRESS, and the engine's network and travel errors are logged.

local M = {}

local ctx = nil
local hostArmed = false
local failureHooksDone = false

-- Indexed by ENetworkFailure / ETravelFailure.
local NET_FAILURE = { [0] = "NetDriverAlreadyExists", "NetDriverCreateFailure", "NetDriverListenFailure",
    "ConnectionLost", "ConnectionTimeout", "FailureReceived", "OutdatedClient", "OutdatedServer",
    "PendingConnectionFailure", "NetGuidMismatch", "NetChecksumMismatch" }
local TRAVEL_FAILURE = { [0] = "NoLevel", "LoadMapFailure", "InvalidURL", "PackageMissing", "PackageVersion",
    "NoDownload", "TravelFailure", "CheatCommands", "PendingNetGameCreateFailure", "CloudSaveFailure",
    "ServerTravelFailure", "ClientTravelFailure" }

local function log(...) ctx.log(...) end

local function try_hook(path, fn)
    local ok, err = pcall(RegisterHook, path, fn)
    log("hook %s: %s", path, ok and "ok" or ("FAILED " .. tostring(err)))
end

local function fstr(p)
    local ok, s = pcall(function() return p:get():ToString() end)
    return ok and s or "?"
end

local function enum_name(tbl, p)
    local ok, v = pcall(function() return p:get() end)
    if not ok then return "?" end
    return string.format("%s(%s)", tbl[v] or "?", tostring(v))
end

local function console(cmd)
    local pc = ctx.local_pc()
    if not pc then log("no PlayerController for console command"); return end
    log("console: %s", cmd)
    ctx.kismet():ExecuteConsoleCommand(pc:GetWorld(), cmd, pc)
end

-- Reopening the map ourselves (open <map>?listen) skips save loading and starts a new game,
-- so arming adds "listen" to the menu's own OpenLevel call when a save is loaded.
local function on_open_level(levelName, options)
    local opts = fstr(options)
    log("OpenLevel: level=%s options='%s'", levelName, opts)
    if not hostArmed then return end
    if levelName:find("Menu") then return end -- don't host the main menu
    if opts:lower():find("listen") then return end
    local newOpts = (opts == "" or opts == "?") and "listen" or (opts .. "?listen")
    local ok, err = pcall(function() options:set(newOpts) end)
    if ok then
        log("  rewrote options to '%s' (now '%s')", newOpts, fstr(options))
        hostArmed = false
        ctx.stop_log_for_travel()
    else
        log("  FAILED to rewrite options: %s", tostring(err))
    end
end

-- ctx: log, role, join_address, local_pc(), net_state(world), kismet(), stop_log_for_travel()
function M.install(context)
    ctx = context
    -- Logged to see how the menu loads a save.
    try_hook("/Script/Engine.GameplayStatics:OpenLevel", function(self, world, levelName, absolute, options)
        local name = select(2, pcall(function() return levelName:get():ToString() end))
        local ok, err = pcall(on_open_level, tostring(name), options)
        if not ok then log("OpenLevel hook error: %s", tostring(err)) end
    end)
    try_hook("/Script/Engine.GameplayStatics:OpenLevelBySoftObjectPtr", function(self, world, level, absolute, options)
        local name = select(2, pcall(function() return level:get():ToString() end))
        local ok, err = pcall(on_open_level, tostring(name), options)
        if not ok then log("OpenLevelBySoftObjectPtr hook error: %s", tostring(err)) end
    end)
    try_hook("/Script/Engine.KismetSystemLibrary:ExecuteConsoleCommand", function(self, world, command)
        log("ExecuteConsoleCommand: %s", fstr(command))
    end)
end

-- The game instance BP may not be loaded at startup, so this waits for the first map load.
-- Both the native event and the BP override are tried; whichever exists fires.
function M.on_map_loaded()
    if failureHooksDone then return end
    failureHooksDone = true
    for _, owner in ipairs({ "/Script/Engine.GameInstance",
                             "/Game/Blueprints/GSSGameInstance_BP.GSSGameInstance_BP_C" }) do
        try_hook(owner .. ":HandleNetworkError", function(self, failureType, isServer)
            log("NETWORK ERROR: %s isServer=%s", enum_name(NET_FAILURE, failureType),
                tostring(select(2, pcall(function() return isServer:get() end))))
        end)
        try_hook(owner .. ":HandleTravelError", function(self, failureType)
            log("TRAVEL ERROR: %s", enum_name(TRAVEL_FAILURE, failureType))
        end)
    end
end

function M.toggle_host()
    if ctx.role == "client" then return end -- key press meant for the host window
    hostArmed = not hostArmed
    if hostArmed then
        log("Ctrl+F11: HOST ARMED. Go to the main menu and load your save; it will open as a listen server.")
    else
        log("Ctrl+F11: host disarmed")
    end
end

function M.join()
    if ctx.role == "host" then return end -- key press meant for the client window
    local pc = ctx.local_pc()
    if pc and ctx.net_state(pc:GetWorld()) == "ListenServer" then
        log("Shift+F11 ignored: this instance is hosting (press Shift+F11 in the client window)")
        return
    end
    ctx.stop_log_for_travel()
    console("open " .. ctx.join_address)
end

return M
