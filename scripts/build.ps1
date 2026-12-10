<#
.SYNOPSIS
  Configure and build the mod (or the off-game unit tests) with Visual Studio's bundled CMake.
.EXAMPLE
  .\scripts\build.ps1                  # build GSSCoop.dll (Game__Shipping__Win64)
  .\scripts\build.ps1 -Fast            # build GSSCoopFast.dll, unoptimized, in about half the time
  .\scripts\build.ps1 -Target UE4SS    # build only UE4SS (toolchain smoke test)
  .\scripts\build.ps1 -Tests           # build + run core unit tests (no UE4SS needed)
  .\scripts\build.ps1 -Tests -Asan     # the same with AddressSanitizer, in build\tests-asan
  .\scripts\build.ps1 -Reconfigure     # force the CMake configure step
#>
param(
    [string] $Target = 'GSSCoop',
    [string] $Config = 'Game__Shipping__Win64',
    [switch] $Fast,
    [switch] $Tests,
    [switch] $Asan,
    [switch] $Reconfigure
)
$ErrorActionPreference = 'Stop'
$root = Resolve-Path (Join-Path $PSScriptRoot '..')

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
if (-not (Test-Path $cmake)) { $cmake = 'cmake' }
$generator = if ($vs -match '\\18\\') { 'Visual Studio 18 2026' } else { 'Visual Studio 17 2022' }

function Invoke-Checked([string[]] $cmdArgs, [string] $hide = '') {
    # PowerShell 5.1 turns native stderr into terminating errors under 'Stop'; judge by exit code instead.
    $ErrorActionPreference = 'Continue'
    if ($hide) { & $cmake @cmdArgs | Where-Object { $_ -notmatch $hide } } else { & $cmake @cmdArgs }
    if ($LASTEXITCODE -ne 0) { throw "cmake $($cmdArgs -join ' ') failed ($LASTEXITCODE)" }
}

# Configuring the UE4SS tree takes ~40 s. Once a build dir exists, the VS generator's ZERO_CHECK
# project re-runs CMake by itself when a CMakeLists.txt changes, so only configure a fresh dir.
function Initialize-BuildDir([string] $src, [string] $bin, [string[]] $extra = @()) {
    if ($Reconfigure -or -not (Test-Path (Join-Path $bin 'CMakeCache.txt'))) {
        Invoke-Checked (@('-S', $src, '-B', $bin, '-G', $generator, '-A', 'x64') + $extra)
    }
}

# Every build already uses all cores, so two at once (agents in separate worktrees) only slow each
# other down. Builds on this machine take turns.
$buildLock = New-Object System.Threading.Mutex($false, 'GSSCoopBuild')
try {
    if (-not $buildLock.WaitOne(0)) {
        Write-Host 'Another build is running, waiting for it to finish.'
        [void] $buildLock.WaitOne()
    }
} catch [System.Threading.AbandonedMutexException] {
    # the previous build was killed while holding the lock; it is ours now
}

$testExit = 0
$clBefore = $env:_CL_
try {
    if ($Tests) {
        $src = Join-Path $root 'mod\tests'
        if ($Asan) {
            $bin = Join-Path $root 'build\tests-asan'
            Initialize-BuildDir $src $bin @('-DGSS_ASAN=ON')
            # The ASan runtime DLL sits next to cl.exe and must match it, so take the compiler CMake picked.
            $found = Select-String -Path (Join-Path $bin 'CMakeFiles\*\CMakeCXXCompiler.cmake') `
                -Pattern 'set\(CMAKE_CXX_COMPILER "(.+)"\)' | Select-Object -First 1
            if ($found) { $env:PATH = "$(Split-Path $found.Matches[0].Groups[1].Value);$env:PATH" }
        } else {
            $bin = Join-Path $root 'build\tests'
            Initialize-BuildDir $src $bin
        }
        Invoke-Checked @('--build', $bin, '--config', 'Debug')
        & (Join-Path $bin 'Debug\GSSCoopTests.exe')
        $testExit = $LASTEXITCODE
    } else {
        $bin = Join-Path $root 'build\mod'
        Initialize-BuildDir $root $bin
        $hide = ''
        if ($Fast) {
            # cl appends _CL_ to its command line, so this turns the optimizer off for this build only.
            # GSSCoopFast keeps its own objects, so the optimized ones of GSSCoop are never mixed in.
            $Target = 'GSSCoopFast'
            $env:_CL_ = '/Od /Ob0'
            $hide = 'D9025' # cl says once per batch that /Od replaced /O2
        }
        Invoke-Checked @('--build', $bin, '--config', $Config, '--target', $Target, '--', '/m', '/v:minimal') $hide
        Write-Host "Built $Target ($Config). Output under $bin"
    }
} finally {
    if ($Fast) { $env:_CL_ = $clBefore }
    $buildLock.ReleaseMutex()
}
exit $testExit
