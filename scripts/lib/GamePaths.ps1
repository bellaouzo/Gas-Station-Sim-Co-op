# Where the game is, for every dev script. collect-logs.ps1 ships with the mod and finds it by itself.
# Order: the script's -GameDir, then $env:GSS_GAME_DIR, then the default Steam library below.

$script:DefaultGameDir = 'D:\SteamLibrary\steamapps\common\Gas Station Simulator'

function Get-GameDir([string] $GameDir) {
    if ($GameDir) { return $GameDir }
    if ($env:GSS_GAME_DIR) { return $env:GSS_GAME_DIR }
    $script:DefaultGameDir
}

function Get-GameWin64([string] $GameDir) { Join-Path (Get-GameDir $GameDir) 'GSS2\Binaries\Win64' }

# Every running game instance. The process names start with GSS2 (GSS2-Win64-Shipping and its launcher).
function Get-GameProcess { @(Get-Process -Name 'GSS2*' -ErrorAction SilentlyContinue) }

function Assert-GameClosed([string] $Action) {
    $running = Get-GameProcess
    if (-not $running.Count) { return }
    $ids = ($running | ForEach-Object Id) -join ', '
    throw "The game is running (pid $ids). Close every instance before you $Action; UE4SS holds the mod DLLs open and reads mods.txt only at start."
}
