-- CoopProbe dumps: run every UE4SS dumper in one go.
--   F11                      dump now
--   auto-dump flag file      Mods/CoopProbe/dump-on-load.txt (created by scripts/dump-game.ps1):
--                            dumps once ~8 s after a gameplay map loads, then deletes the flag.
-- Writes Mods/CoopProbe/dumps-done.txt when finished so the script knows it can collect.
-- Dumpers only see classes that are loaded, so dump with a save loaded, not at the main menu.

local M = {}

local MOD_DIRS = { "ue4ss/Mods/CoopProbe/", "Mods/CoopProbe/" }

local function mod_file(name)
    for _, dir in ipairs(MOD_DIRS) do
        local f = io.open(dir .. "enabled.txt", "r")
        if f then f:close(); return dir .. name end
    end
    return MOD_DIRS[1] .. name
end

local function exists(path)
    local f = io.open(path, "r")
    if f then f:close(); return true end
    return false
end

local running = false

-- Runs on an async thread (keybind / ExecuteWithDelay), the same way UE4SS's Keybinds mod does.
function M.dump_all(log)
    if running then log("dump already running"); return end
    running = true
    local steps = {
        { "object dump", DumpAllObjects },
        { "CXX headers", GenerateSDK },
        { "USMAP", DumpUSMAP },
        { "Lua types", GenerateLuaTypes },
        { "actor dump", DumpAllActors },
    }
    local results = {}
    for _, step in ipairs(steps) do
        local name, fn = step[1], step[2]
        if type(fn) ~= "function" then
            results[#results + 1] = name .. "=missing"
        else
            log("dumping " .. name .. " ...")
            local ok, err = pcall(fn)
            results[#results + 1] = name .. "=" .. (ok and "ok" or ("FAILED " .. tostring(err)))
        end
    end
    local summary = table.concat(results, ", ")
    log("dumps finished: " .. summary)
    local f = io.open(mod_file("dumps-done.txt"), "w")
    if f then f:write(os.date("%Y-%m-%d %H:%M:%S "), summary, "\n"); f:close() end
    running = false
end

-- Call from the map-loaded hook with the loaded map path.
function M.on_map_loaded(map_path, log)
    if map_path:find("Menu") then return end
    local flag = mod_file("dump-on-load.txt")
    if not exists(flag) then return end
    os.remove(flag)
    log("auto-dump armed for " .. map_path .. "; starting in 8 s (game may freeze briefly)")
    ExecuteWithDelay(8000, function() M.dump_all(log) end)
end

return M
