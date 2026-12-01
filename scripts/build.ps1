<#
.SYNOPSIS
  Configure and build the mod (or the off-game unit tests) with Visual Studio's bundled CMake.
.EXAMPLE
  .\scripts\build.ps1                  # build GSSCoop.dll (Game__Shipping__Win64)
  .\scripts\build.ps1 -Target UE4SS    # build only UE4SS (toolchain smoke test)
  .\scripts\build.ps1 -Tests           # build + run core unit tests (no UE4SS needed)
#>
param(
    [string] $Target = 'GSSCoop',
    [string] $Config = 'Game__Shipping__Win64',
    [switch] $Tests
)
$ErrorActionPreference = 'Stop'
$root = Resolve-Path (Join-Path $PSScriptRoot '..')

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
if (-not (Test-Path $cmake)) { $cmake = 'cmake' }
$generator = if ($vs -match '\\18\\') { 'Visual Studio 18 2026' } else { 'Visual Studio 17 2022' }

function Invoke-Checked([string[]] $cmdArgs) {
    # PowerShell 5.1 turns native stderr into terminating errors under 'Stop'; judge by exit code instead.
    $ErrorActionPreference = 'Continue'
    & $cmake @cmdArgs
    if ($LASTEXITCODE -ne 0) { throw "cmake $($cmdArgs -join ' ') failed ($LASTEXITCODE)" }
}

if ($Tests) {
    $src = Join-Path $root 'mod\GSSCoop\tests'
    $bin = Join-Path $root 'build\tests'
    Invoke-Checked @('-S', $src, '-B', $bin, '-G', $generator, '-A', 'x64')
    Invoke-Checked @('--build', $bin, '--config', 'Debug')
    & (Join-Path $bin 'Debug\GSSCoopTests.exe')
    exit $LASTEXITCODE
}

$bin = Join-Path $root 'build\mod'
Invoke-Checked @('-S', $root, '-B', $bin, '-G', $generator, '-A', 'x64')
Invoke-Checked @('--build', $bin, '--config', $Config, '--target', $Target, '--', '/m', '/v:minimal')
Write-Host "Built $Target ($Config). Output under $bin"
