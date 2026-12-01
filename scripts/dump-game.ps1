<#
.SYNOPSIS
  Generate all UE4SS dumps (objects, CXX headers, USMAP, Lua types, actors) and collect them
  into research\dumps\<steam build>\ (git-ignored: game IP).
.DESCRIPTION
  1. Deploys CoopProbe and arms its auto-dump flag.
  2. Starts the game. YOU load a save (dumpers only see loaded classes).
  3. ~8 s after the gameplay map loads, CoopProbe runs every dumper (the game may freeze a bit).
  4. This script waits for Mods\CoopProbe\dumps-done.txt and copies everything into the repo.
  Use -CollectOnly to just copy existing dumps (e.g. after pressing F11 in game yourself).
#>
param(
    [string] $GameDir = 'D:\SteamLibrary\steamapps\common\Gas Station Simulator',
    [int] $TimeoutMinutes = 20,
    [switch] $CollectOnly
)
$ErrorActionPreference = 'Stop'
$root = Resolve-Path (Join-Path $PSScriptRoot '..')
$win64 = Join-Path $GameDir 'GSS2\Binaries\Win64'
$ue4ss = Join-Path $win64 'ue4ss'
$probe = Join-Path $ue4ss 'Mods\CoopProbe'
$done = Join-Path $probe 'dumps-done.txt'

$manifest = Get-ChildItem (Split-Path (Split-Path $GameDir)) -Filter 'appmanifest_1149620.acf' -ErrorAction SilentlyContinue
$build = if ($manifest -and ((Get-Content $manifest.FullName -Raw) -match '"buildid"\s+"(\d+)"')) { $Matches[1] } else { 'unknown' }
$out = Join-Path $root "research\dumps\build-$build"

function Wait-ForDumps {
    if (Get-Process -Name 'GSS2*' -ErrorAction SilentlyContinue) { throw 'Close the game first.' }
    & (Join-Path $PSScriptRoot 'deploy.ps1') -Mod CoopProbe -GameDir $GameDir
    Remove-Item $done -ErrorAction SilentlyContinue
    Set-Content (Join-Path $probe 'dump-on-load.txt') 'armed by scripts/dump-game.ps1' -Encoding ascii

    Start-Process -FilePath (Join-Path $win64 'GSS2-Win64-Shipping.exe') -WorkingDirectory $win64
    Write-Host ''
    Write-Host '>>> Game starting. LOAD A SAVE (the dump runs ~8 s after you are in the station). <<<' -ForegroundColor Cyan
    $deadline = (Get-Date).AddMinutes($TimeoutMinutes)
    while (-not (Test-Path $done)) {
        if ((Get-Date) -gt $deadline) { throw "No dumps after $TimeoutMinutes min. Press F11 in game, then rerun with -CollectOnly." }
        if (-not (Get-Process -Name 'GSS2*' -ErrorAction SilentlyContinue)) { throw 'Game closed before the dump finished.' }
        Start-Sleep -Seconds 3
    }
    Write-Host ("Dump finished: " + (Get-Content $done)) -ForegroundColor Green
    Start-Sleep -Seconds 2   # let file handles close
}

function Copy-Dumps {
    New-Item -ItemType Directory -Force $out | Out-Null
    $found = @()
    foreach ($base in @($win64, $ue4ss)) {
        foreach ($name in @('UE4SS_ObjectDump.txt', 'CXXHeaderDump', 'UHTHeaderDump', 'UE4SS_SDK')) {
            $p = Join-Path $base $name
            if (Test-Path $p) { Copy-Item $p $out -Recurse -Force; $found += $name }
        }
        # v4 names: GSS2-<engine version>-<ue4ss sha>.usmap and <timestamp>-ue4ss_actor_data.csv (newest wins).
        foreach ($pattern in @('*.usmap', '*ue4ss_actor_data*.csv', '*ActorDump*')) {
            Get-ChildItem $base -Filter $pattern -File -ErrorAction SilentlyContinue |
                Sort-Object LastWriteTime -Descending | Select-Object -First 1 |
                ForEach-Object { Copy-Item $_.FullName $out -Force; $found += $_.Name }
        }
    }
    $types = Join-Path $ue4ss 'Mods\shared\types'
    if (Test-Path $types) { Copy-Item $types (Join-Path $out 'lua-types') -Recurse -Force; $found += 'lua-types' }
    if ($found.Count -eq 0) { throw "No dump outputs found under $win64" }
    Write-Host "Collected into ${out}:"
    $found | Sort-Object -Unique | ForEach-Object { Write-Host "  $_" }
}

if (-not $CollectOnly) { Wait-ForDumps }
Copy-Dumps
