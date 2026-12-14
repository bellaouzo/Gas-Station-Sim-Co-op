<#
.SYNOPSIS
  Compare a CoopProbe Ctrl+F4 snapshot with the baseline from the last checked build: pass or fail.
.DESCRIPTION
  Takes the last "== snapshot ==" of each probe log. Every read in the baseline (warehouse racks,
  wallet, trash bins, shelf count, clock, names file) must be in the current snapshot, and none may
  have more unread values (<none>, nil, ?) than the baseline had. Values such as money and capacities
  are expected to differ and are not compared. With both names files, actor classes found in the
  baseline but not now are listed as WARN, since they also depend on the save.
  The snapshot itself needs the game: load a save, press Ctrl+F4, then run this. Exits 1 on any FAIL.
.EXAMPLE
  .\scripts\compare-probe.ps1 -Baseline research\probe\2026-12-01_reads_probe-host.log
#>
param(
    [string] $Baseline,
    [string] $Current,
    [string] $BaselineNames,
    [string] $CurrentNames,
    [string] $GameDir,
    [string] $Root = (Join-Path $PSScriptRoot '..')
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'lib\GamePaths.ps1')
if (-not $Current) { $Current = Join-Path (Get-GameWin64 $GameDir) 'ue4ss\Mods\CoopProbe\probe-solo.log' }
if (-not $Baseline) {
    $Baseline = Get-ChildItem (Join-Path $Root 'research\probe') -Filter '*reads_probe-*.log' -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty FullName
    if (-not $Baseline) { throw 'No research\probe\*reads_probe-*.log; pass -Baseline.' }
}

# key -> line, from the last snapshot in the log, without the time stamps.
function Read-Snapshot([string] $path) {
    $lines = @(Get-Content -LiteralPath $path | ForEach-Object { $_ -replace '^\d\d:\d\d:\d\d ', '' })
    $start = -1
    for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -eq '== snapshot ==') { $start = $i } }
    if ($start -lt 0) { throw "$path has no '== snapshot ==' (press Ctrl+F4 with a save loaded)" }
    $reads = [ordered]@{}
    for ($i = $start + 1; $i -lt $lines.Count; $i++) {
        $line = $lines[$i]
        $key = switch -Regex ($line) {
            '^warehouse rack (\S+)' { "warehouse rack $($Matches[1])"; break }
            '^wallet: ' { 'wallet'; break }
            '^bin (.+?) CurrentCapacity=' { "bin $($Matches[1])"; break }
            '^\d+ shelves' { 'shelves'; break }
            '^clock: ' { 'clock'; break }
            '^(wrote \d+|could not write) .*names' { 'names'; break }
            default { $null }
        }
        if ($key) { $reads[$key] = $line }
        if ($key -eq 'names') { break }
    }
    $reads
}

# How many values a line failed to read.
function Get-Unread([string] $line) {
    $n = ([regex]::Matches($line, '<none>|\bnil\b|=\?(\s|$)|\s\?(\s|$)|no local player state|could not write')).Count
    if ($line -match '^0 shelves') { $n++ }
    $n
}

$before = Read-Snapshot $Baseline
$after = Read-Snapshot $Current
$fails = 0; $warns = 0
foreach ($key in $before.Keys) {
    if (-not $after.Contains($key)) { Write-Host "FAIL  $key  not in the current snapshot" -ForegroundColor Red; $fails++; continue }
    $was = Get-Unread $before[$key]; $now = Get-Unread $after[$key]
    if ($now -gt $was) { Write-Host "FAIL  $key  reads less than before: $($after[$key])" -ForegroundColor Red; $fails++ }
}
foreach ($key in $after.Keys) { if (-not $before.Contains($key)) { Write-Host "NEW   $($after[$key])" } }
if ($before['shelves'] -and $after['shelves'] -and $before['shelves'] -ne $after['shelves']) {
    Write-Host "WARN  shelf count was '$($before['shelves'])', now '$($after['shelves'])' (another save?)" -ForegroundColor Yellow; $warns++
}

if ($BaselineNames -and $CurrentNames) {
    $classes = { param($p) Get-Content -LiteralPath $p | ForEach-Object { ($_ -split ' ', 2)[0] } | Sort-Object -Unique }
    $present = @(& $classes $CurrentNames)
    foreach ($c in & $classes $BaselineNames) {
        if ($present -notcontains $c) { Write-Host "WARN  no actor of class $c now" -ForegroundColor Yellow; $warns++ }
    }
}

Write-Host "baseline: $Baseline"
Write-Host "current:  $Current"
Write-Host ("{0} reads compared: {1} fail, {2} warn" -f $before.Count, $fails, $warns)
if ($fails) { exit 1 }
exit 0
