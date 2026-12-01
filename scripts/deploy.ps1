<#
.SYNOPSIS
  Install a mod from .\mod\<Mod> into the game's UE4SS Mods folder.
.DESCRIPTION
  Lua mod (no CMakeLists.txt): the folder is copied as-is.
  C++ mod (has CMakeLists.txt): the built DLL goes to Mods\<Mod>\dlls\main.dll and
  "<Mod> : 1" is added to mods.txt above the Keybinds line (UE4SS install guide).
  Existing Mods\<Mod>\config\ is preserved.
.EXAMPLE
  .\scripts\deploy.ps1 -Mod CoopProbe
  .\scripts\deploy.ps1 -Mod GSSCoop
#>
param(
    [Parameter(Mandatory)] [string] $Mod,
    [string] $GameDir = 'D:\SteamLibrary\steamapps\common\Gas Station Simulator',
    [string] $Config = 'Game__Shipping__Win64'
)
$ErrorActionPreference = 'Stop'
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
    $dll = Get-ChildItem (Join-Path $root 'build\mod') -Recurse -Filter "$Mod.dll" -ErrorAction SilentlyContinue |
        Where-Object { $_.DirectoryName -like "*$Config*" } |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $dll) { throw "No built $Mod.dll for $Config. Run .\scripts\build.ps1 first." }

    $dlls = Join-Path $dst 'dlls'
    New-Item -ItemType Directory -Force $dlls | Out-Null
    Copy-Item $dll.FullName (Join-Path $dlls 'main.dll') -Force
    Write-Host "Copied $($dll.FullName)"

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
Write-Host "Deployed $Mod -> $dst"
