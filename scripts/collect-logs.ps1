<#
.SYNOPSIS
  Zip the co-op mod's logs, config and the newest crash reports onto the Desktop.
.DESCRIPTION
  Collects UE4SS.log and mods.txt, the GSSCoop logs and config, CoopProbe logs, the game's own logs,
  the newest game crash folder (minidump and crash context) and the newest UE4SS crash dump into
  Desktop\gsscoop-logs-<date>.zip, ready to attach to a bug report. build.txt in the zip names the
  installed GSSCoop and UE4SS builds, so a crash can be matched with its symbols.
  In the text files the Windows account folder is replaced with %USERPROFILE%, and the machine and
  account IDs in the crash context are removed. Steam names and IDs in the GSSCoop logs stay: they
  tie the host's and the client's logs together. A minidump holds the threads' stacks and the list
  of loaded files.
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
$script:crashInfo = @()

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
    if ($dest -match '\.(log|ini|txt|xml|runtime-xml)$') { Remove-PersonalData $dest }
    Write-Host "  $Rel"
    $script:count++
}

function Remove-PersonalData([string] $Path) {
    try {
        $reader = New-Object System.IO.StreamReader($Path, $true)
        try { $text = $reader.ReadToEnd(); $encoding = $reader.CurrentEncoding } finally { $reader.Dispose() }
        $clean = $text
        foreach ($profileDir in @($env:USERPROFILE, $env:USERPROFILE.Replace('\', '/'))) {
            $clean = $clean -replace [regex]::Escape($profileDir), '%USERPROFILE%'
        }
        $clean = $clean -replace '<(MachineId|LoginId|EpicAccountId|UserName)>[^<]*</\1>', '<$1>removed</$1>'
        if ($clean -cne $text) { [System.IO.File]::WriteAllText($Path, $clean, $encoding) }
    }
    catch {
        Write-Warning "Could not clean $Path ($($_.Exception.Message))"
    }
}

# Which builds were installed, so a crash can be matched with the right symbols.
function Write-BuildInfo {
    $lines = @("collected $(Get-Date -Format 'yyyy-MM-dd HH:mm')")
    $coop = if ($modsRoot) { Join-Path $modsRoot 'GSSCoop' } else { '' }
    $release = Join-Path $coop 'release.txt'
    $releaseText = ''
    if ($coop -and (Test-Path $release)) { $releaseText = Get-Content $release -Raw; $lines += $releaseText.Trim() }
    else { $lines += 'no release.txt: not installed from a release zip' }
    $main = Join-Path $coop 'dlls\main.dll'
    if ($coop -and (Test-Path $main)) {
        $hash = (Get-FileHash $main -Algorithm SHA256).Hash.ToLowerInvariant()
        $kind = if ($releaseText -match [regex]::Escape($hash)) { 'the release build' } else { 'a dev build' }
        $lines += "installed main.dll=sha256:$hash ($kind), written $((Get-Item $main).LastWriteTime.ToString('yyyy-MM-dd HH:mm'))"
    }
    foreach ($dll in @((Join-Path $win64 'ue4ss\UE4SS.dll'), (Join-Path $win64 'UE4SS.dll'))) {
        if (Test-Path $dll) {
            $info = (Get-Item $dll).VersionInfo
            $lines += "UE4SS.dll $($info.FileMajorPart).$($info.FileMinorPart).$($info.FileBuildPart) ($($info.ProductVersion))"
            break
        }
    }
    if ($script:crashInfo) { $lines += $script:crashInfo }
    Set-Content -Path (Join-Path $stage 'build.txt') -Value $lines -Encoding ascii
    Write-Host '  build.txt'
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
        Copy-Matching $modsRoot 'mods.txt' 'ue4ss'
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
            $script:crashInfo += "game crash folder $($crash.Name), written $($crash.LastWriteTime.ToString('yyyy-MM-dd HH:mm'))"
        }
    }

    # UE4SS writes crash_<time>.dmp for a crash the engine's own handler doesn't take.
    $dump = Get-ChildItem -LiteralPath (Join-Path $win64 'ue4ss'), $win64 -Filter 'crash_*.dmp' -File -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($dump -and $dump.Length -gt 200MB) {
        Write-Host "  Left out $($dump.Name): $([int]($dump.Length / 1MB)) MB is too big to attach (FullMemoryDump is on)."
    }
    elseif ($dump) {
        Copy-LogFile $dump.FullName "ue4ss\$($dump.Name)"
        $script:crashInfo += "UE4SS crash dump $($dump.Name), written $($dump.LastWriteTime.ToString('yyyy-MM-dd HH:mm'))"
    }

    if ($script:count -eq 0) {
        Write-Host 'No logs found. Is the game folder right? Pass -GameDir to point at it.'
        return
    }
    Write-BuildInfo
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
