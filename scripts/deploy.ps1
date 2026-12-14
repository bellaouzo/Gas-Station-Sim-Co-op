<#
.SYNOPSIS
  Install a mod from .\mod\<Mod> into the game's UE4SS Mods folder.
.DESCRIPTION
  Lua mods are copied as-is. C++ mods (with a CMakeLists.txt) get the built DLL as
  dlls\main.dll, their ui folder if they have one, and a "<Mod> : 1" line in mods.txt above Keybinds.
.EXAMPLE
  .\scripts\deploy.ps1 -Mod CoopProbe
  .\scripts\deploy.ps1 -Mod GSSCoop
  .\scripts\deploy.ps1 -Mod GSSCoop -Fast    # the unoptimized build from build.ps1 -Fast
  The game folder comes from -GameDir, else GSS_GAME_DIR, else the default Steam library (lib\GamePaths.ps1).
  Refuses while the game runs.
#>
param(
    [Parameter(Mandatory)] [string] $Mod,
    [string] $GameDir,
    [string] $Config = 'Game__Shipping__Win64',
    [switch] $Fast
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'lib\GamePaths.ps1')
$GameDir = Get-GameDir $GameDir
Assert-GameClosed 'deploy'
$root = Resolve-Path (Join-Path $PSScriptRoot '..')

$src = Join-Path $root "mod\$Mod"
if (-not (Test-Path $src)) { throw "No mod folder: $src" }

$win64 = Join-Path $GameDir 'GSS2\Binaries\Win64'
# UE4SS 3.x+ keeps Mods under ue4ss\; older builds put Mods next to the exe.
$modsRoot = @((Join-Path $win64 'ue4ss\Mods'), (Join-Path $win64 'Mods')) |
    Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $modsRoot) { throw "UE4SS Mods folder not found under $win64. Install UE4SS first (see README)." }
$dst = Join-Path $modsRoot $Mod

function Install-LuaMod {
    if (Test-Path $dst) { Remove-Item $dst -Recurse -Force }
    Copy-Item $src $dst -Recurse
}

function Install-CppMod {
    $name = if ($Fast) { "${Mod}Fast" } else { $Mod }
    $dll = Get-ChildItem (Join-Path $root 'build\mod') -Recurse -Filter "$name.dll" -ErrorAction SilentlyContinue |
        Where-Object { $_.DirectoryName -like "*$Config*" } |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $dll) { throw "No built $name.dll for $Config. Run .\scripts\build.ps1 first." }

    $dlls = Join-Path $dst 'dlls'
    New-Item -ItemType Directory -Force $dlls | Out-Null
    Copy-Item $dll.FullName (Join-Path $dlls 'main.dll') -Force
    Write-Host "Copied $($dll.FullName)"
    if ($Mod -eq 'GSSCoop') { Copy-Item (Join-Path $PSScriptRoot 'collect-logs.ps1') $dst -Force }
    $ui = Join-Path $src 'ui'
    if (Test-Path $ui) {
        New-Item -ItemType Directory -Force (Join-Path $dst 'ui') | Out-Null
        Copy-Item (Join-Path $ui '*') (Join-Path $dst 'ui') -Force
    }

    $modsTxt = Join-Path $modsRoot 'mods.txt'
    $lines = [System.Collections.Generic.List[string]](Get-Content $modsTxt)
    if (-not ($lines | Where-Object { $_ -match "^\s*$Mod\s*:" })) {
        $at = $lines.FindIndex([Predicate[string]] { param($l) $l -match '^\s*;.*[Kk]eybinds|^\s*Keybinds\s*:' })
        if ($at -lt 0) { $at = $lines.Count }
        $lines.Insert($at, "$Mod : 1")
        Set-Content -Path $modsTxt -Value $lines -Encoding ascii
        Write-Host "Enabled $Mod in $modsTxt"
    }
}

if (Test-Path (Join-Path $src 'CMakeLists.txt')) { Install-CppMod } else { Install-LuaMod }
Write-Host "Deployed $Mod to $dst"
