-- CoopProbe research mod. Ctrl+F2 transform log, Ctrl+F3 test marker, F11 dump all. Ctrl+F11 and
-- Shift+F11 are the listen-server spike in listen.lua. Ctrl+F4/F6/F8 are the live
-- reads in reads.lua. Avoid F1, F5, F7, F9 (game keys that ignore modifiers) and F10 (Windows menu).

-- uispike.lua hooks the pause path and draws on the HUD every frame, so it stays off unless this is
-- true or the game was started with COOPPROBE_UISPIKE=1.
local UI_SPIKE = false

local JOIN_ADDRESS = "127.0.0.1"

-- UE4SS keybinds fire in every running instance, focused or not, and all share one UE4SS.log.
-- launch-two.ps1 sets GSSCOOP_ROLE per process so we can gate keys and log per instance.
local ROLE = "solo"
pcall(function() ROLE = os.getenv("GSSCOOP_ROLE") or "solo" end)

local TAG = "[CoopProbe:" .. ROLE .. "] "
local logFile = nil
pcall(function()
    logFile = io.open("ue4ss/Mods/CoopProbe/probe-" .. ROLE .. ".log", "w")
        or io.open("Mods/CoopProbe/probe-" .. ROLE .. ".log", "w")
end)

local function log(fmt, ...)
    local ok, msg = pcall(string.format, fmt, ...)
    msg = ok and msg or fmt
    print(TAG .. msg .. "\n")
    if logFile then
        pcall(function()
            logFile:write(os.date("%H:%M:%S "), msg, "\n")
            logFile:flush()
        end)
    end
end

local dumps_ok, dumps = pcall(require, "dumps")
if not dumps_ok then log("dumps.lua not loaded: %s", tostring(dumps)); dumps = nil end
local reads_ok, reads = pcall(require, "reads")
local patience_ok, patience = pcall(require, "patience")
local carwatch_ok, carwatch = pcall(require, "carwatch")
local animdump_ok, animdump = pcall(require, "animdump")
local pricecheck_ok, pricecheck = pcall(require, "pricecheck")
local renowncheck_ok, renowncheck = pcall(require, "renowncheck")
if not (renowncheck_ok and renowncheck.enabled()) then renowncheck = nil end
if not animdump_ok then log("animdump.lua not loaded: %s", tostring(animdump)); animdump = nil end
if not carwatch_ok then log("carwatch.lua not loaded: %s", tostring(carwatch)); carwatch = nil end
if not patience_ok then log("patience.lua not loaded: %s", tostring(patience)); patience = nil end
if not reads_ok then log("reads.lua not loaded: %s", tostring(reads)); reads = nil end
local uispike = nil
pcall(function() UI_SPIKE = UI_SPIKE or os.getenv("COOPPROBE_UISPIKE") == "1" end)
if UI_SPIKE then
    local ok, mod = pcall(require, "uispike")
    if ok then uispike = mod; pcall(uispike.start, log) else log("uispike.lua not loaded: %s", tostring(mod)) end
end

local function valid(obj)
    return obj ~= nil and obj.IsValid ~= nil and obj:IsValid()
end

local function safe(name, fn)
    return function(...)
        local args = { ... }
        ExecuteInGameThread(function()
            local ok, err = pcall(fn, table.unpack(args))
            if not ok then log("%s failed: %s", name, tostring(err)) end
        end)
    end
end

local function cdo(path)
    local o = StaticFindObject(path)
    if valid(o) then return o end
    return nil
end

local function GameplayStatics() return cdo("/Script/Engine.Default__GameplayStatics") end
local function KismetSystem()   return cdo("/Script/Engine.Default__KismetSystemLibrary") end

local function LocalPlayerController()
    local pcs = FindAllOf("PlayerController")
    if pcs then
        for _, pc in ipairs(pcs) do
            if valid(pc) and pc:IsLocalPlayerController() then return pc end
        end
    end
    return nil
end

local function LocalPawn()
    local pc = LocalPlayerController()
    if pc and valid(pc.Pawn) then return pc.Pawn, pc end
    return nil, pc
end

-- "World /Game/Maps/Foo.Foo" becomes "/Game/Maps/Foo"
local function WorldPackagePath(world)
    local full = world:GetFullName()
    local path = full:match("^%S+%s+([^%.]+)")
    return path or full
end

local function NetState(world)
    local ksl = KismetSystem()
    if not ksl then return "?" end
    if ksl:IsStandalone(world) then return "Standalone" end
    if ksl:IsDedicatedServer(world) then return "DedicatedServer" end
    if ksl:IsServer(world) then return "ListenServer" end
    return "Client"
end

local function fmtVec(v) return string.format("(%.0f, %.0f, %.0f)", v.X, v.Y, v.Z) end
local function fmtRot(r) return string.format("(P%.0f Y%.0f R%.0f)", r.Pitch, r.Yaw, r.Roll) end

local function PlayerCount()
    local gs = FindFirstOf("GameStateBase")
    if valid(gs) then
        local ok, n = pcall(function() return gs.PlayerArray:GetArrayNum() end)
        if ok then return n end
    end
    return -1
end

local function ReportOnce(header)
    local pawn, pc = LocalPawn()
    if not pc then log("%s: no local PlayerController yet", header); return end
    local world = pc:GetWorld()
    log("%s: map=%s net=%s players=%d", header, WorldPackagePath(world), NetState(world), PlayerCount())
    log("  controller=%s", pc:GetClass():GetFullName())
    local gm = FindFirstOf("GameModeBase")
    if valid(gm) then log("  gamemode=%s", gm:GetClass():GetFullName()) end
    if pawn then
        log("  pawn=%s", pawn:GetClass():GetFullName())
        log("  pos=%s rot=%s vel=%s", fmtVec(pawn:K2_GetActorLocation()),
            fmtRot(pawn:K2_GetActorRotation()), fmtVec(pawn:GetVelocity()))
    else
        log("  pawn=<none>")
    end
end

local logging = false
local loadingMap = false
local loopStarted = false
local function StartLoop()
    if loopStarted then return end
    loopStarted = true
    LoopAsync(1000, function()
        if logging and not loadingMap then
            ExecuteInGameThread(function()
                local ok, err = pcall(ReportOnce, "tick")
                if not ok then log("tick failed: %s", tostring(err)) end
            end)
        end
        return false -- keep looping
    end)
end

local MESH_CANDIDATES = {
    "/Engine/BasicShapes/Cube.Cube",
    "/Engine/BasicShapes/Cylinder.Cylinder",
    "/Engine/EngineMeshes/Sphere.Sphere",
    "/Engine/EngineMeshes/Cube.Cube",
}

local function FindMarkerMesh()
    for _, path in ipairs(MESH_CANDIDATES) do
        local m = StaticFindObject(path)
        if not valid(m) and LoadAsset then
            pcall(function() m = LoadAsset(path) end)
        end
        if valid(m) then return m, path end
    end
    return nil
end

local marker = nil
local function SpawnMarker()
    local pawn, pc = LocalPawn()
    if not pawn then log("Ctrl+F3: no pawn"); return end
    local loc = pawn:K2_GetActorLocation()
    local fwd = pawn:GetActorForwardVector()
    local pos = { X = loc.X + fwd.X * 200, Y = loc.Y + fwd.Y * 200, Z = loc.Z }

    if valid(marker) then
        marker:K2_SetActorLocation(pos, false, {}, true)
        log("Ctrl+F3: moved marker to %s", fmtVec(pos))
        return
    end

    local gs, cls = GameplayStatics(), StaticFindObject("/Script/Engine.StaticMeshActor")
    if not gs or not valid(cls) then log("Ctrl+F3: GameplayStatics/StaticMeshActor not found"); return end
    local xf = {
        Rotation = { X = 0, Y = 0, Z = 0, W = 1 },
        Translation = pos,
        Scale3D = { X = 0.5, Y = 0.5, Z = 1.8 },
    }
    -- CollisionHandlingOverride 1 = AlwaysSpawn
    local actor = gs:BeginDeferredActorSpawnFromClass(pc:GetWorld(), cls, xf, 1, nil)
    if not valid(actor) then log("Ctrl+F3: BeginDeferredActorSpawnFromClass returned nothing"); return end
    gs:FinishSpawningActor(actor, xf)

    local comp = actor.StaticMeshComponent
    comp:SetMobility(2) -- Movable
    local mesh, path = FindMarkerMesh()
    if mesh then
        comp:SetStaticMesh(mesh)
        log("Ctrl+F3: spawned marker %s with mesh %s at %s", actor:GetFullName(), path, fmtVec(pos))
    else
        log("F6: spawned %s but found no engine mesh (tried %d paths); actor is invisible",
            actor:GetFullName(), #MESH_CANDIDATES)
    end
    marker = actor
end

-- Travel commands turn the transform log off first, so a crash during travel can't be blamed on it.
local function StopLogForTravel()
    if logging then logging = false; log("transform log OFF for travel") end
end

local function TryHook(path, fn)
    local ok, err = pcall(RegisterHook, path, fn)
    log("hook %s: %s", path, ok and "ok" or ("FAILED " .. tostring(err)))
end

TryHook("/Script/Engine.PlayerController:ClientRestart", function(self, newPawn)
    local ok, err = pcall(function()
        local p = newPawn:get()
        log("ClientRestart: pc=%s pawn=%s", self:get():GetFullName(),
            valid(p) and p:GetClass():GetFullName() or "<none>")
    end)
    if not ok then log("ClientRestart hook error: %s", tostring(err)) end
end)

NotifyOnNewObject("/Script/Engine.PlayerController", function(pc)
    log("new PlayerController: %s", pc:GetFullName())
end)

local listen_ok, listen = pcall(require, "listen")
if listen_ok then
    listen.install({
        log = log, role = ROLE, join_address = JOIN_ADDRESS, local_pc = LocalPlayerController,
        net_state = NetState, kismet = KismetSystem, stop_log_for_travel = StopLogForTravel,
    })
else
    log("listen.lua not loaded: %s", tostring(listen)); listen = nil
end

if RegisterLoadMapPreHook then
    RegisterLoadMapPreHook(function() loadingMap = true end)
end

if RegisterLoadMapPostHook then
    RegisterLoadMapPostHook(function()
        marker = nil
        ExecuteWithDelay(2000, function()
            ExecuteInGameThread(function()
                loadingMap = false
                if listen then pcall(listen.on_map_loaded) end
                pcall(ReportOnce, "map loaded")
                local pc = LocalPlayerController()
                if dumps and pc then pcall(dumps.on_map_loaded, WorldPackagePath(pc:GetWorld()), log) end
                if renowncheck then pcall(renowncheck.on_map_loaded, log) end
                if uispike and pc then
                    local ok, err = pcall(uispike.on_map_loaded, WorldPackagePath(pc:GetWorld()))
                    if not ok then log("uispike map load failed: %s", tostring(err)) end
                end
            end)
        end)
    end)
end

RegisterKeyBind(Key.F2, { ModifierKey.CONTROL }, safe("Ctrl+F2", function()
    logging = not logging
    loadingMap = false -- in case a load never fired its post hook
    StartLoop()
    log("transform log %s", logging and "ON" or "OFF")
    if logging then ReportOnce("Ctrl+F2") end
end))
RegisterKeyBind(Key.F3, { ModifierKey.CONTROL }, safe("Ctrl+F3", SpawnMarker))
if listen then
    RegisterKeyBind(Key.F11, { ModifierKey.CONTROL }, safe("Ctrl+F11", listen.toggle_host))
    RegisterKeyBind(Key.F11, { ModifierKey.SHIFT }, safe("Shift+F11", listen.join))
end
if reads then
    RegisterKeyBind(Key.F4, { ModifierKey.CONTROL }, safe("Ctrl+F4", function() reads.snapshot(ROLE, log) end))
    RegisterKeyBind(Key.F6, { ModifierKey.CONTROL }, safe("Ctrl+F6", function() reads.toggle_watch(log) end))
    RegisterKeyBind(Key.F8, { ModifierKey.CONTROL }, safe("Ctrl+F8", function() reads.time_test(log) end))
end
if animdump then
    RegisterKeyBind(Key.F6, { ModifierKey.SHIFT }, safe("Shift+F6", function() animdump.dump(log) end))
end
if carwatch then
    RegisterKeyBind(Key.F4, { ModifierKey.SHIFT }, safe("Shift+F4", function() carwatch.toggle(log) end))
end
if patience then
    RegisterKeyBind(Key.F2, { ModifierKey.SHIFT }, safe("Shift+F2", function() patience.toggle(log) end))
end
if pricecheck_ok then
    RegisterKeyBind(Key.F12, { ModifierKey.CONTROL }, safe("Ctrl+F12", function() pricecheck.check(log) end))
end
if uispike then
    RegisterKeyBind(Key.F3, { ModifierKey.SHIFT }, safe("Shift+F3", uispike.add_menu_buttons))
    RegisterKeyBind(Key.F8, { ModifierKey.SHIFT }, safe("Shift+F8", function()
        uispike.dump_menu()
        log("ui pause state: %s", uispike.pause_state())
    end))
end
-- Dumpers run off the game thread (like UE4SS's own Keybinds mod), so no ExecuteInGameThread here.
RegisterKeyBind(Key.F11, function()
    if dumps and ROLE ~= "client" then dumps.dump_all(log) end
end)

log("loaded as role '%s' (log file: %s). Ctrl+F2=log Ctrl+F3=marker Ctrl+F11=arm host Shift+F11=join %s F11=dump all, "
    .. "Ctrl+F4=snapshot Ctrl+F6=watch Ctrl+F8=time test Shift+F2=patience Shift+F4=car watch Shift+F6=anim dump Ctrl+F12=price board", ROLE, logFile and "yes" or "NO", JOIN_ADDRESS)
