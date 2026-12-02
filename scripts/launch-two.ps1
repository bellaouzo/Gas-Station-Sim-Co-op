<#
.SYNOPSIS
  Start two windowed game instances for local co-op testing, laid out side by side.
.DESCRIPTION
  Running the exe outside Steam needs steam_appid.txt next to it (created if missing).
  Steam must be running.
  Layout: the primary screen is split into one column per instance (left = host). Each column
  holds the game on top and its UE4SS Debugging Tools window below it, kept always on top.
  The UE4SS text consoles are minimized. Other screens are left alone.
.EXAMPLE
  .\scripts\launch-two.ps1               # start both instances and lay them out
  .\scripts\launch-two.ps1 -LayoutOnly   # lay out instances that are already running
#>
param(
    [string] $GameDir = 'D:\SteamLibrary\steamapps\common\Gas Station Simulator',
    [int] $Count = 2,
    [int] $WindowWaitSeconds = 90,
    [switch] $LayoutOnly
)
$ErrorActionPreference = 'Stop'

$win64 = Join-Path $GameDir 'GSS2\Binaries\Win64'
$exe = Join-Path $win64 'GSS2-Win64-Shipping.exe'
if (-not (Test-Path $exe)) { throw "Game exe not found: $exe" }

. (Join-Path $PSScriptRoot 'lib\WindowLayout.ps1')

Add-Type -AssemblyName System.Windows.Forms
$main = ([System.Windows.Forms.Screen]::PrimaryScreen).WorkingArea

function Set-Layout([object[]] $Procs) {
    $colW = [math]::Floor($main.Width / $Procs.Count)
    for ($i = 0; $i -lt $Procs.Count; $i++) {
        $w = Get-GameWindows $Procs[$i].Id
        $x = $main.X + $i * $colW
        $gameBottom = $main.Y
        if ($w.Game) {
            $gameH = (Get-VisibleRect $w.Game).Height
            Set-VisibleRect $w.Game $x $main.Y $colW $gameH
            $gameBottom = $main.Y + $gameH
        }
        if ($w.Gui) {
            Set-VisibleRect $w.Gui $x $gameBottom $colW ($main.Bottom - $gameBottom) -TopMost
        }
        if ($w.Console) {
            Set-Minimized $w.Console
        }
    }
}

if ($LayoutOnly) {
    $running = @(Get-Process -Name 'GSS2*' -ErrorAction SilentlyContinue | Sort-Object StartTime)
    if (-not $running) { throw 'No game instance is running.' }
    Set-Layout $running
    Write-Host "Laid out $($running.Count) running instances."
    return
}

$appId = Join-Path $win64 'steam_appid.txt'
if (-not (Test-Path $appId)) {
    Set-Content -Path $appId -Value '1149620' -Encoding ascii -NoNewline
    Write-Host "Created $appId"
}

if (Get-Process -Name 'GSS2*' -ErrorAction SilentlyContinue) {
    throw 'A game instance is already running. Close it first so the roles line up (left = host, right = client).'
}

# Initial client size: 16:9 inside the column, minus the window frame. Set-Layout fixes the rest.
$colW = [math]::Floor($main.Width / $Count)
$resX = $colW - 16
$resY = [math]::Round($resX * 9 / 16)

# UE4SS keybinds fire in every instance, so CoopProbe gates them on GSSCOOP_ROLE.
$procs = @()
try {
    for ($i = 0; $i -lt $Count; $i++) {
        $role = if ($i -eq 0) { 'host' } else { 'client' }
        $env:GSSCOOP_ROLE = $role
        $x = $main.X + $i * $colW
        $procs += Start-Process -FilePath $exe -WorkingDirectory $win64 -PassThru `
            -ArgumentList '-windowed', "-ResX=$resX", "-ResY=$resY", "-WinX=$x", "-WinY=$($main.Y)", '-log'
        Write-Host "Started instance $($i + 1) as $role"
        if ($i -lt $Count - 1) { Start-Sleep -Seconds 8 }  # let the first instance grab Steam first
    }
}
finally {
    Remove-Item Env:GSSCOOP_ROLE -ErrorAction SilentlyContinue
}

# The game window only appears once the engine is up; wait for every instance's windows.
$deadline = (Get-Date).AddSeconds($WindowWaitSeconds)
do {
    Start-Sleep -Seconds 2
    $ready = @($procs | Where-Object { $w = Get-GameWindows $_.Id; $w.Game -and $w.Gui }).Count
} while ($ready -lt $procs.Count -and (Get-Date) -lt $deadline)
if ($ready -lt $procs.Count) { Write-Warning "Only $ready of $($procs.Count) instances showed their windows; laying out what is there." }

Set-Layout $procs
# The engine can still resize its window while it finishes starting up, so place everything once more.
Start-Sleep -Seconds 10
Set-Layout $procs
Write-Host "Laid out $($procs.Count) instances on a $($main.Width)x$($main.Height) screen."
Write-Host "Per-instance logs: $win64\ue4ss\Mods\CoopProbe\probe-host.log / probe-client.log"
