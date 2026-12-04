<#
.SYNOPSIS
  Zip the co-op mod's logs, config and the newest crash report onto the Desktop.
.DESCRIPTION
  Collects UE4SS.log, the GSSCoop logs and config, CoopProbe logs, the game's own logs and the
  newest crash folder into Desktop\gsscoop-logs-<date>.zip, ready to attach to a bug report.
  Works from the repo or from the installed mod folder; the game folder is found from where the
  script lives, else the default Steam path is used.
.EXAMPLE
  .\scripts\collect-logs.ps1
  .\collect-logs.ps1 -GameDir 'E:\Games\Gas Station Simulator'
#>
param(
    [string] $GameDir,
    # skip the "press Enter" at the end (for runs from a terminal)
    [switch] $NoPause
)
$ErrorActionPreference = 'Stop'

function Find-GameDir {
    $dir = $PSScriptRoot
    while ($dir) {
        if (Test-Path (Join-Path $dir 'GSS2-Win64-Shipping.exe')) {
            return (Resolve-Path (Join-Path $dir '..\..\..')).Path
        }
        if (Test-Path (Join-Path $dir 'GSS2\Binaries\Win64\GSS2-Win64-Shipping.exe')) { return $dir }
        $dir = Split-Path $dir -Parent
    }
    'D:\SteamLibrary\steamapps\common\Gas Station Simulator'
}

if (-not $GameDir) { $GameDir = Find-GameDir }
Write-Host "Game folder: $GameDir"

$win64 = Join-Path $GameDir 'GSS2\Binaries\Win64'
$modsRoot = @((Join-Path $win64 'ue4ss\Mods'), (Join-Path $win64 'Mods')) |
    Where-Object { Test-Path $_ } | Select-Object -First 1
$saved = Join-Path $env:LOCALAPPDATA 'GSS2\Saved'

$stage = Join-Path $env:TEMP ("gsscoop-logs-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $stage | Out-Null
$script:count = 0

# The game keeps its logs open for writing, which plain Copy-Item can refuse.
function Copy-LogFile([string] $Path, [string] $Rel) {
    $dest = Join-Path $stage $Rel
    New-Item -ItemType Directory -Force (Split-Path $dest -Parent) | Out-Null
    try {
        Copy-Item -LiteralPath $Path $dest -Force
    }
    catch {
        try {
            $in = [System.IO.File]::Open($Path, 'Open', 'Read', 'ReadWrite')
            try {
                $out = [System.IO.File]::Create($dest)
                try { $in.CopyTo($out) } finally { $out.Dispose() }
            }
            finally { $in.Dispose() }
        }
        catch {
            Write-Warning "Skipped $Path ($($_.Exception.Message))"
            return
        }
    }
    Write-Host "  $Rel"
    $script:count++
}

function Copy-Matching([string] $Dir, [string] $Filter, [string] $RelDir) {
    if (-not (Test-Path $Dir)) { return }
    foreach ($f in Get-ChildItem -LiteralPath $Dir -Filter $Filter -File -ErrorAction SilentlyContinue) {
        Copy-LogFile $f.FullName (Join-Path $RelDir $f.Name)
    }
}

try {
    Write-Host 'Collecting:'
    foreach ($log in @((Join-Path $win64 'ue4ss\UE4SS.log'), (Join-Path $win64 'UE4SS.log'))) {
        if (Test-Path $log) { Copy-LogFile $log 'ue4ss\UE4SS.log'; break }
    }
    if ($modsRoot) {
        Copy-Matching (Join-Path $modsRoot 'GSSCoop') '*.log' 'GSSCoop'
        Copy-Matching (Join-Path $modsRoot 'GSSCoop\logs') '*.log' 'GSSCoop\logs'
        Copy-Matching (Join-Path $modsRoot 'GSSCoop\config') 'GSSCoop.ini' 'GSSCoop'
        Copy-Matching (Join-Path $modsRoot 'CoopProbe') 'probe-*.log' 'CoopProbe'
    }
    Copy-Matching (Join-Path $saved 'Logs') '*.log' 'Saved-Logs'
    # launch-two.ps1 gives each client instance its own Saved_<name> folder.
    foreach ($other in Get-ChildItem (Split-Path $saved) -Directory -Filter 'Saved_*' -ErrorAction SilentlyContinue) {
        Copy-Matching (Join-Path $other.FullName 'Logs') '*.log' "$($other.Name)-Logs"
    }

    $crashes = Join-Path $saved 'Crashes'
    if (Test-Path $crashes) {
        $crash = Get-ChildItem -LiteralPath $crashes -Directory |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if ($crash) {
            foreach ($f in Get-ChildItem -LiteralPath $crash.FullName -Recurse -File) {
                $rel = $f.FullName.Substring($crash.FullName.Length).TrimStart('\')
                Copy-LogFile $f.FullName (Join-Path "Crash-$($crash.Name)" $rel)
            }
        }
    }

    if ($script:count -eq 0) {
        Write-Host 'No logs found. Is the game folder right? Pass -GameDir to point at it.'
        return
    }
    $desktop = [Environment]::GetFolderPath('Desktop')
    if (-not $desktop -or -not (Test-Path $desktop)) { $desktop = $env:USERPROFILE }
    $zip = Join-Path $desktop ("gsscoop-logs-{0}.zip" -f (Get-Date -Format 'yyyyMMdd-HHmm'))
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
    # Compress-Archive treats [ and ] in paths as wildcards and fails on some PowerShell setups.
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip)
    Write-Host "Saved $($script:count) files to $zip"
}
catch {
    Write-Host "Failed: $($_.Exception.Message)" -ForegroundColor Red
    Write-Host 'Send the newest files in ue4ss\Mods\GSSCoop\logs and ue4ss\UE4SS.log from the game folder instead.'
}
finally {
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    # "Run with PowerShell" closes the window as soon as the script ends.
    if (-not $NoPause -and [Environment]::UserInteractive) { Read-Host 'Press Enter to close' | Out-Null }
}
