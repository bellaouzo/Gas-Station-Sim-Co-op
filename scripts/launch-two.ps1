<#
.SYNOPSIS
  Start two windowed game instances for local co-op testing, laid out side by side.
.DESCRIPTION
  Running the exe outside Steam needs steam_appid.txt next to it (created if missing).
  Steam must be running.
  Layout: the primary screen is split into one column per instance (left = host). Each column
  holds the game on top (16:9) and its UE4SS text console below it. The UE4SS Debugging Tools window,
  once opened with Ctrl+O, goes over the console and stays on top. Other screens are left alone.
  Loading a save applies the game's own resolution setting, which resizes and moves the window, so
  a hidden watcher puts the windows back until every instance has closed.
  With -Auto the host loads its latest save and hosts by itself (GSSCOOP_AUTO=host). The client is
  started once the host's log says it is hosting, and joins 127.0.0.1 from the main menu.
  Each client keeps its saves, settings and engine logs in its own folder,
  %LOCALAPPDATA%\GSS2\Saved_Client (Saved_Client2, ...), through the engine's -saveddirsuffix flag,
  so its save guard never touches the host's saves. A new folder starts as a copy of the host's
  SaveGames and Config. The mod reads the same flag, so the deployed build must have that change.
  -ClientSaves '' puts every instance back on the host's folder.
.EXAMPLE
  .\scripts\launch-two.ps1               # start both instances, lay them out and keep them there
  .\scripts\launch-two.ps1 -Auto         # the same, then host and join without touching the menus
  .\scripts\launch-two.ps1 -LayoutOnly   # lay out instances that are already running, once
  .\scripts\launch-two.ps1 -Watch        # keep running instances laid out until they close
#>
param(
    [string] $GameDir,
    [int] $Count = 2,
    [int] $WindowWaitSeconds = 90,
    [switch] $Auto,
    [int] $HostWaitSeconds = 180,
    [switch] $LayoutOnly,
    [switch] $Watch,
    [ValidatePattern('^[A-Za-z0-9_]*$')]
    [string] $ClientSaves = 'Client'
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'lib\GamePaths.ps1')
$GameDir = Get-GameDir $GameDir

$win64 = Join-Path $GameDir 'GSS2\Binaries\Win64'
$exe = Join-Path $win64 'GSS2-Win64-Shipping.exe'
if (-not (Test-Path $exe)) { throw "Game exe not found: $exe" }

. (Join-Path $PSScriptRoot 'lib\WindowLayout.ps1')
. (Join-Path $PSScriptRoot 'lib\CoopLogs.ps1')

Add-Type -AssemblyName System.Windows.Forms
$main = ([System.Windows.Forms.Screen]::PrimaryScreen).WorkingArea

# A new client folder gets the host's saves (so Continue has something to load) and settings.
function Initialize-ClientSaved([string] $Suffix) {
    $root = Join-Path $env:LOCALAPPDATA 'GSS2'
    $dir = Join-Path $root "Saved_$Suffix"
    $saves = Join-Path $dir 'SaveGames'
    $hostSaves = Join-Path $root 'Saved\SaveGames'
    if (-not (Test-Path (Join-Path $saves 'SaveSlots.sav')) -and (Test-Path $hostSaves)) {
        New-Item -ItemType Directory -Force $saves | Out-Null
        Copy-Item (Join-Path $hostSaves '*') $saves -Force
        Write-Host "Copied the host's saves to $saves"
    }
    $config = Join-Path $dir 'Config'
    $hostConfig = Join-Path $root 'Saved\Config'
    if (-not (Test-Path $config) -and (Test-Path $hostConfig)) {
        Copy-Item -Recurse $hostConfig $config
    }
    $dir
}

function Get-Running {
    @(Get-Process -Name 'GSS2*' -ErrorAction SilentlyContinue | Sort-Object StartTime)
}

# Puts every window where it belongs. Returns how many windows had to be moved.
function Set-Layout([object[]] $Procs) {
    $moved = 0
    $colW = [math]::Floor($main.Width / $Procs.Count)
    for ($i = 0; $i -lt $Procs.Count; $i++) {
        $w = Get-GameWindows $Procs[$i].Id
        $x = $main.X + $i * $colW
        $gameBottom = $main.Y
        if ($w.Game) {
            $extra = Get-FrameExtra $w.Game
            $gameH = [math]::Round(($colW - $extra.Width) * 9 / 16) + $extra.Height
            if (-not (Test-VisibleRect $w.Game $x $main.Y $colW $gameH)) {
                Set-VisibleRect $w.Game $x $main.Y $colW $gameH
                $moved++
            }
            $gameBottom = $main.Y + $gameH
        }
        # The text console fills the space under the game; the UE4SS window, once opened, covers it.
        $belowH = $main.Bottom - $gameBottom
        if ($w.Console -and $belowH -gt 0) {
            Set-Restored $w.Console
            if (-not (Test-VisibleRect $w.Console $x $gameBottom $colW $belowH)) {
                Set-VisibleRect $w.Console $x $gameBottom $colW $belowH -NoActivate
                $moved++
            }
        }
        if ($w.Gui -and $belowH -gt 0) {
            if (-not (Test-VisibleRect $w.Gui $x $gameBottom $colW $belowH)) {
                Set-VisibleRect $w.Gui $x $gameBottom $colW $belowH -TopMost
                $moved++
            }
        }
    }
    $moved
}

if ($Watch) {
    while ($true) {
        $running = Get-Running
        if (-not $running) { return }
        [void](Set-Layout $running)
        Start-Sleep -Seconds 1
    }
}

if ($LayoutOnly) {
    $running = Get-Running
    if (-not $running) { throw 'No game instance is running.' }
    [void](Set-Layout $running)
    Write-Host "Laid out $($running.Count) running instances."
    return
}

$appId = Join-Path $win64 'steam_appid.txt'
if (-not (Test-Path $appId)) {
    Set-Content -Path $appId -Value '1149620' -Encoding ascii -NoNewline
    Write-Host "Created $appId"
}

if (Get-Running) {
    throw 'A game instance is already running. Close it first so the roles line up (left = host, right = client).'
}

# Initial client size: 16:9 inside the column, minus the window frame. Set-Layout fixes the rest.
$colW = [math]::Floor($main.Width / $Count)
$resX = $colW - 16
$resY = [math]::Round($resX * 9 / 16)

# UE4SS keybinds fire in every instance, so CoopProbe gates them on GSSCOOP_ROLE.
$procs = @()
$clientDirs = @()
try {
    for ($i = 0; $i -lt $Count; $i++) {
        $role = if ($i -eq 0) { 'host' } else { 'client' }
        $env:GSSCOOP_ROLE = $role
        $env:GSSCOOP_HOST_TOOLS = '1'
        if ($Auto) { $env:GSSCOOP_AUTO = if ($i -eq 0) { 'host' } else { 'join:127.0.0.1' } }
        $x = $main.X + $i * $colW
        $launchArgs = @('-windowed', "-ResX=$resX", "-ResY=$resY", "-WinX=$x", "-WinY=$($main.Y)", '-log')
        if ($i -gt 0 -and $ClientSaves) {
            $suffix = if ($i -eq 1) { $ClientSaves } else { "$ClientSaves$i" }
            $clientDirs += [pscustomobject]@{ Dir = (Initialize-ClientSaved $suffix); Since = (Get-Date) }
            $launchArgs += "-saveddirsuffix=$suffix"
        }
        $started = Get-Date
        $procs += Start-Process -FilePath $exe -WorkingDirectory $win64 -PassThru -ArgumentList $launchArgs
        Write-Host "Started instance $($i + 1) as $role"
        if ($i -ge $Count - 1) { break }
        if ($Auto -and $i -eq 0) {
            Write-Host "Waiting up to $HostWaitSeconds s for the host to load its save and host..."
            $hosting = Wait-CoopLogLine -LogDir (Get-CoopLogDir $win64) -Role 'host' -Since $started `
                -Pattern '\[session\] hosting on' -FailPattern ' error \[(session|net)\]' -Process $procs[0] -TimeoutSeconds $HostWaitSeconds
            if (-not $hosting.Ok) { throw "The host did not start hosting: $($hosting.Line)" }
            Write-Host "Host is up: $($hosting.Line)"
        }
        else {
            Start-Sleep -Seconds 8  # let the first instance grab Steam first
        }
    }
}
finally {
    Remove-Item Env:GSSCOOP_ROLE -ErrorAction SilentlyContinue
    Remove-Item Env:GSSCOOP_AUTO -ErrorAction SilentlyContinue
    Remove-Item Env:GSSCOOP_HOST_TOOLS -ErrorAction SilentlyContinue
}

# The game window only appears once the engine is up; wait for every instance's windows.
$deadline = (Get-Date).AddSeconds($WindowWaitSeconds)
do {
    Start-Sleep -Seconds 2
    # With GuiConsoleVisible = 0 the UE4SS window only exists after Ctrl+O; the watcher places it then.
    $ready = @($procs | Where-Object { (Get-GameWindows $_.Id).Game }).Count
} while ($ready -lt $procs.Count -and (Get-Date) -lt $deadline)
if ($ready -lt $procs.Count) { Write-Warning "Only $ready of $($procs.Count) instances showed their windows; laying out what is there." }

# The engine writes its log under the Saved folder at startup, so a fresh log shows the flag took.
foreach ($c in $clientDirs) {
    $fresh = Get-ChildItem (Join-Path $c.Dir 'Logs') -Filter '*.log' -ErrorAction SilentlyContinue |
        Where-Object { $_.LastWriteTime -ge $c.Since }
    if (-not $fresh) { Write-Warning "No new engine log in $($c.Dir)\Logs; that client may be using the host's saves." }
    else { Write-Host "Client saves: $($c.Dir)" }
}

[void](Set-Layout $procs)
Start-Process -FilePath 'powershell.exe' -WindowStyle Hidden -ArgumentList @(
    '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-GameDir', "`"$GameDir`"", '-Watch')
Write-Host "Laid out $($procs.Count) instances on a $($main.Width)x$($main.Height) screen; a hidden watcher keeps them there until they close."
Write-Host "Per-instance logs: $(Get-CoopLogDir $win64)\gsscoop-<role>-<start time>.log"
