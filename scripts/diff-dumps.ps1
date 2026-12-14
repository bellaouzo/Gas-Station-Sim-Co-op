<#
.SYNOPSIS
  List what changed between two game builds in the classes and structs the mod depends on.
.DESCRIPTION
  The names come from the mod source: every "/Script/..." and "/Game/..." path (hooks, LayoutTable
  groups, lookups) gives its class, and every "FSomething (File.hpp)" note next to a hand-written
  offset gives a struct. Each is looked up in the CXXHeaderDump of both builds, and any member,
  offset, size or function line that differs is printed.
  -Old and -New take a dump folder or a build ID. Without them the two newest builds under
  research\dumps are compared, each through its -full dump when there is one.
  Exits 1 when something the mod uses changed or is gone, 0 otherwise.
.EXAMPLE
  .\scripts\diff-dumps.ps1
  .\scripts\diff-dumps.ps1 -Old 22000268 -New research\dumps\build-23000000-full
#>
param(
    [string] $Old,
    [string] $New,
    [string] $Root = (Join-Path $PSScriptRoot '..')
)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path $Root).Path
$dumps = Join-Path $Root 'research\dumps'

function Get-BuildDirs {
    $dirs = Get-ChildItem $dumps -Directory -ErrorAction SilentlyContinue | Where-Object { Test-Path (Join-Path $_.FullName 'CXXHeaderDump') }
    $byBuild = $dirs | Group-Object { $_.Name -replace '-full$' }
    foreach ($g in $byBuild) {
        $n = 0L; [void][long]::TryParse(($g.Name -replace '^build-'), [ref]$n)
        $pick = $g.Group | Sort-Object { $_.Name -like '*-full' } -Descending | Select-Object -First 1
        [pscustomobject]@{ Id = $n; Dir = $pick.FullName }
    }
}

function Resolve-Dump([string] $spec) {
    if (Test-Path $spec) { $dir = (Resolve-Path $spec).Path }
    else {
        $dir = @("build-$spec-full", "build-$spec") | ForEach-Object { Join-Path $dumps $_ } | Where-Object { Test-Path $_ } | Select-Object -First 1
        if (-not $dir) { throw "no dump for '$spec' under $dumps" }
    }
    $headers = Join-Path $dir 'CXXHeaderDump'
    if (-not (Test-Path $headers)) { throw "$dir has no CXXHeaderDump" }
    $headers
}

if (-not $Old -or -not $New) {
    $builds = @(Get-BuildDirs | Sort-Object Id -Descending)
    if ($builds.Count -lt 2) { throw "need dumps of two builds under $dumps, or -Old and -New" }
    if (-not $New) { $New = $builds[0].Dir }
    if (-not $Old) { $Old = @($builds | Where-Object { $_.Dir -ne (Resolve-Path $New).Path })[0].Dir }
}
$oldDir = Resolve-Dump $Old
$newDir = Resolve-Dump $New

# The names the mod depends on, each with one place that names it. Blueprint classes only show up in a
# dump that loaded them, so one missing from the new dump isn't proof it is gone.
$wanted = [ordered]@{}
$native = New-Object 'System.Collections.Generic.HashSet[string]'
$src = Get-ChildItem (Join-Path $Root 'mod\GSSCoop\src') -Recurse -File -Include '*.cpp', '*.h'
function Add-Name([string] $name, $hit, [bool] $isNative) {
    if (-not $wanted.Contains($name)) { $wanted[$name] = "$($hit.Filename):$($hit.LineNumber)" }
    if ($isNative) { [void]$native.Add($name) }
}
foreach ($hit in $src | Select-String -Pattern '"/(Script|Game)/[^".:]+\.(\w+)(?::[^"]*)?"' -AllMatches) {
    foreach ($m in $hit.Matches) { Add-Name $m.Groups[2].Value $hit ($m.Groups[1].Value -eq 'Script') }
}
foreach ($hit in $src | Select-String -Pattern '\b(F[A-Z]\w+) \(\w+\.hpp\)' -AllMatches) {
    foreach ($m in $hit.Matches) { Add-Name $m.Groups[1].Value $hit $true }
}

# The header dump names classes with their U/A/F prefix; paths name them without it.
$lookup = @{}
foreach ($name in $wanted.Keys) { foreach ($p in '', 'U', 'A', 'F') { $lookup["$p$name"] = $name } }

# name -> its lines, from "class X : ..." or "struct X" to "}; // Size: ...", spaces collapsed.
function Read-Blocks([string] $dir) {
    $blocks = @{}
    foreach ($file in Get-ChildItem $dir -Filter '*.hpp') {
        $name = $null; $lines = $null
        foreach ($line in [IO.File]::ReadLines($file.FullName)) {
            if (-not $name) {
                if ($line -match '^(?:class|struct) (\w+)' -and $lookup.ContainsKey($Matches[1])) {
                    $name = $lookup[$Matches[1]]; $lines = New-Object System.Collections.Generic.List[string]
                    $lines.Add(($line.Trim() -replace '\s+', ' '))
                }
                continue
            }
            $t = $line.Trim() -replace '\s+', ' '
            if ($t -and $t -ne '{') { $lines.Add($t) }
            if ($line.StartsWith('};')) { $blocks[$name] = $lines.ToArray(); $name = $null }
        }
    }
    $blocks
}

$before = Read-Blocks $oldDir
$after = Read-Blocks $newDir
$changed = 0; $gone = 0; $absent = 0; $unloaded = 0
foreach ($name in $wanted.Keys) {
    $a = $before[$name]; $b = $after[$name]
    if (-not $a -and -not $b) { $absent++; continue }
    if (-not $b -and -not $native.Contains($name)) {
        Write-Host "MISSING  $name  (a Blueprint; the new dump may not have loaded it; used at $($wanted[$name]))" -ForegroundColor Yellow
        $unloaded++; continue
    }
    if (-not $b) { Write-Host "GONE     $name  (used at $($wanted[$name]))" -ForegroundColor Red; $gone++; continue }
    if (-not $a) { Write-Host "NEW      $name  (only in the new dump; used at $($wanted[$name]))" -ForegroundColor Yellow; continue }
    $diff = @(Compare-Object $a $b -SyncWindow ([Math]::Max($a.Count, $b.Count)))
    if (-not $diff) { continue }
    $changed++
    Write-Host "CHANGED  $name  (used at $($wanted[$name]))" -ForegroundColor Red
    foreach ($d in $diff | Sort-Object { $_.SideIndicator -eq '=>' }) {
        $sign = if ($d.SideIndicator -eq '<=') { '-' } else { '+' }
        Write-Host "    $sign $($d.InputObject)"
    }
}
Write-Host ("old: {0}" -f $oldDir)
Write-Host ("new: {0}" -f $newDir)
Write-Host ("{0} names from the mod: {1} changed, {2} gone, {3} Blueprint(s) missing from the new dump, {4} in neither dump" -f
    $wanted.Count, $changed, $gone, $unloaded, $absent)
if ($changed -or $gone) { exit 1 }
exit 0
