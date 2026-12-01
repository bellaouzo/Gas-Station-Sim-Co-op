<#
.SYNOPSIS
  Start two windowed game instances for local co-op testing.
.DESCRIPTION
  Launching the shipping exe directly (outside Steam) needs steam_appid.txt next to it.
  This script creates it (app 1149620) if missing. Steam must be running.
  If the second instance refuses to start, test with a second PC/VM on the LAN instead.
#>
param(
    [string] $GameDir = 'D:\SteamLibrary\steamapps\common\Gas Station Simulator',
    [int] $Count = 2
)
$ErrorActionPreference = 'Stop'

$win64 = Join-Path $GameDir 'GSS2\Binaries\Win64'
$exe = Join-Path $win64 'GSS2-Win64-Shipping.exe'
if (-not (Test-Path $exe)) { throw "Game exe not found: $exe" }

$appId = Join-Path $win64 'steam_appid.txt'
if (-not (Test-Path $appId)) {
    Set-Content -Path $appId -Value '1149620' -Encoding ascii -NoNewline
    Write-Host "Created $appId"
}

if (Get-Process -Name 'GSS2*' -ErrorAction SilentlyContinue) {
    throw 'A game instance is already running. Close it first so the roles line up (left = host, right = client).'
}

# UE4SS keybinds fire in every instance, so each one gets a role through an env var that
# CoopProbe reads (GSSCOOP_ROLE): F9 works only in the host, F10 only in clients.
try {
    for ($i = 0; $i -lt $Count; $i++) {
        $role = if ($i -eq 0) { 'host' } else { 'client' }
        $env:GSSCOOP_ROLE = $role
        $x = 40 + $i * 980
        Start-Process -FilePath $exe -WorkingDirectory $win64 `
            -ArgumentList '-windowed', '-ResX=960', '-ResY=540', "-WinX=$x", '-WinY=40', '-log'
        Write-Host "Started instance $($i + 1) as $role"
        Start-Sleep -Seconds 8   # let the first instance grab Steam before the next starts
    }
}
finally {
    Remove-Item Env:GSSCOOP_ROLE -ErrorAction SilentlyContinue
}
Write-Host "Per-instance logs: $win64\ue4ss\Mods\CoopProbe\probe-host.log / probe-client.log"
