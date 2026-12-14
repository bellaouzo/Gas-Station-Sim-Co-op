<#
.SYNOPSIS
  Check game class and function names in the mod source and system docs against a UE4SS object dump.
.DESCRIPTION
  Code: every "/Script/..." or "/Game/..." object path literal in mod/GSSCoop/src must exist in the dump
  or in a GSSTracer log under research/traces (Blueprints the dump never loaded show up there).
  Docs: `Class:Function` and full-path spans in docs/systems/*.md are looked up by short class name,
  also without a U/A/F/I prefix, with _C added, and up the class's parents.
  Without -Dump it reads every dump of the highest build ID in research\dumps, -full and plain, since each
  only holds the assets loaded at the time. -NoTraces leaves out the traces, which may be from an older build.
  Exits 1 if a code path is missing. Doc misses are WARN (they include hypotheses and assets the dump
  didn't load) and only fail with -Strict. -Quiet prints failures only.
#>
param(
    [string] $Dump,
    [switch] $Strict,
    [switch] $Quiet, [switch] $NoTraces,
    [string] $Root = (Join-Path $PSScriptRoot '..')
)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path $Root).Path
$watch = [System.Diagnostics.Stopwatch]::StartNew()

if ($Dump) { $dumpFiles = @((Resolve-Path $Dump).Path) }
else {
    $all = Get-ChildItem (Join-Path $Root 'research\dumps\*\UE4SS_ObjectDump.txt') -ErrorAction SilentlyContinue |
        Sort-Object @{ e = { [long]('0' + ($_.Directory.Name -replace '\D')) } }, @{ e = { $_.Directory.Name -like '*-full' } }, LastWriteTime -Descending
    if (-not $all) { throw 'No research\dumps\*\UE4SS_ObjectDump.txt. Run scripts\dump-game.ps1 or pass -Dump.' }
    $build = $all[0].Directory.Name -replace '-full$'
    $dumpFiles = @($all | Where-Object { ($_.Directory.Name -replace '-full$') -eq $build } | ForEach-Object FullName)
}

$ic = [System.StringComparer]::OrdinalIgnoreCase
$paths = New-Object 'System.Collections.Generic.HashSet[string]' $ic
$short = New-Object 'System.Collections.Generic.HashSet[string]' $ic
$classes = New-Object 'System.Collections.Generic.HashSet[string]' $ic
$classAddr = New-Object 'System.Collections.Generic.Dictionary[string,string]' $ic
$superOf = @{}
$nameAt = @{}

function Add-Function([string] $path) {
    $colon = $path.IndexOf(':'); if ($colon -lt 0) { return }
    $dot = $path.LastIndexOf('.', $colon)
    [void]$short.Add($path.Substring($dot + 1))
    [void]$classes.Add($path.Substring($dot + 1, $colon - $dot - 1))
}

# Line format: [addr] Type /Path/Pkg.Object[:Member] [n: ..] ... [sps: superaddr]
for ($k = 0; $k -lt $dumpFiles.Count; $k++) {
    foreach ($line in [System.IO.File]::ReadLines($dumpFiles[$k])) {
        if ($line.Length -lt 20 -or $line[0] -ne '[') { continue }
        $typeEnd = $line.IndexOf(' ', 19)
        if ($typeEnd -lt 0) { continue }
        $type = $line.Substring(19, $typeEnd - 19)
        if ($type.EndsWith('Property')) { continue }
        $pathEnd = $line.IndexOf(' [', $typeEnd)
        if ($pathEnd -lt 0) { $pathEnd = $line.Length }
        if ($pathEnd -le $typeEnd) { continue }   # enum values have no path
        $path = $line.Substring($typeEnd + 1, $pathEnd - $typeEnd - 1)
        [void]$paths.Add($path)

        if ($type -eq 'Function' -or $type -eq 'DelegateFunction' -or $type -eq 'SparseDelegateFunction') { Add-Function $path }
        elseif ($type -eq 'Class' -or $type.EndsWith('BlueprintGeneratedClass')) {
            $addr = "${k}:" + $line.Substring(1, 16)   # addresses are only unique within one dump
            $name = $path.Substring($path.LastIndexOf('.') + 1)
            $nameAt[$addr] = $name
            $classAddr[$name] = $addr
            $sps = $line.IndexOf('[sps: ', $pathEnd)
            if ($sps -ge 0) { $superOf[$addr] = "${k}:" + $line.Substring($sps + 6, 16) }
        }
    }
}

# GSSTracer logs list functions that really ran, including Blueprints the dump didn't load (events).
# Line format: "  27.667 S   /Game/Pkg.Class_C:Func(args)  <instance>"
$traced = 0
foreach ($log in $(if (-not $NoTraces) { Get-ChildItem (Join-Path $Root 'research\traces') -Filter '*.log' -ErrorAction SilentlyContinue })) {
    foreach ($line in [System.IO.File]::ReadLines($log.FullName)) {
        $at = $line.IndexOf(' /Game/')
        if ($at -lt 0) { $at = $line.IndexOf(' /Script/') }
        if ($at -lt 0) { continue }
        $path = $line.Substring($at + 1)
        $cut = $path.IndexOfAny([char[]]'(<')
        $path = $(if ($cut -ge 0) { $path.Substring(0, $cut) } else { $path }).TrimEnd()
        if ($path.IndexOf(':') -lt 0) { continue }
        if ($paths.Add($path)) { $traced++ }
        Add-Function $path
    }
}
$loadTime = $watch.Elapsed.TotalSeconds

function Get-ClassNames([string] $class) {
    $names = @($class, "$($class)_C")
    if ($class -cmatch '^[UAFI][A-Z]') { $names += $class.Substring(1), "$($class.Substring(1))_C" }
    $names
}

# True when a and b are within 2 edits of each other (Levenshtein, case-insensitive).
function Test-Close([string] $a, [string] $b) {
    if ([Math]::Abs($a.Length - $b.Length) -gt 2) { return $false }
    $a = $a.ToLowerInvariant(); $b = $b.ToLowerInvariant(); $prev = [int[]](0..$b.Length)
    for ($i = 1; $i -le $a.Length; $i++) {
        $cur = New-Object int[] ($b.Length + 1); $cur[0] = $i
        for ($j = 1; $j -le $b.Length; $j++) {
            $cost = [int]($a[$i - 1] -ne $b[$j - 1])
            $cur[$j] = [Math]::Min([Math]::Min($prev[$j] + 1, $cur[$j - 1] + 1), $prev[$j - 1] + $cost)
        }
        $prev = $cur
    }
    $prev[$b.Length] -le 2
}

# Best guess for a missing Class:Function. Same class with a longer or misspelled name first,
# then a misspelled class with that function, then the same function on any class.
function Find-Hint([string[]] $names, [string] $func) {
    $near = $null; $other = $null
    foreach ($s in $short) {
        $colon = $s.IndexOf(':'); $c = $s.Substring(0, $colon); $f = $s.Substring($colon + 1)
        if ($names -contains $c) {
            if ($f.IndexOf($func, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) { return $s }
            if (-not $near -and (Test-Close $f $func)) { $near = $s }
        }
        elseif ($f -eq $func) {
            if (-not $near -and (Test-Close $c $names[0])) { $near = $s }
            if (-not $other) { $other = $s }
        }
    }
    if ($near) { $near } else { $other }
}

function Test-ShortRef([string] $class, [string] $func) {
    $names = Get-ClassNames $class
    $known = $false
    foreach ($n in $names) {
        if ($short.Contains("${n}:$func")) { return $null }
        if ($classes.Contains($n) -or $classAddr.ContainsKey($n)) { $known = $true }
        if (-not $classAddr.ContainsKey($n)) { continue }
        $addr = $superOf[$classAddr[$n]]
        while ($addr -and $nameAt.ContainsKey($addr)) {
            if ($short.Contains("$($nameAt[$addr]):$func")) { return $null }
            $addr = $superOf[$addr]
        }
    }
    $why = if ($known) { 'no such function on the class or its parents' } else { 'class not in dump or traces' }
    $hint = Find-Hint $names $func
    if ($hint) { "$why; did you mean $hint" } else { $why }
}

function Get-PathMiss([string] $path) {
    $m = [regex]::Match($path, '\.([^.:]+)(:(.+))?$')
    if (-not $m.Success) { return 'not in dump' }
    $hint = if ($m.Groups[3].Success) { Find-Hint (Get-ClassNames $m.Groups[1].Value) $m.Groups[3].Value }
            else { foreach ($c in $classAddr.Keys) { if (Test-Close $c $m.Groups[1].Value) { $c; break } } }
    if ($hint) { "not in dump; did you mean $hint" } else { 'not in dump' }
}

$objectPath = '^/(Script|Game)/[^.:]+\.[^.:]+(:.+)?$'
$results = New-Object System.Collections.Generic.List[object]
function Add-Miss($kind, $where, $ref, $why) { $results.Add([pscustomobject]@{ Kind = $kind; Where = $where; Ref = $ref; Why = $why }) }

$codeChecked = 0
$hits = Get-ChildItem (Join-Path $Root 'mod\GSSCoop\src') -Recurse -File -Include '*.cpp', '*.h' |
    Select-String -Pattern '"(/(?:Script|Game)/[^"]+)"' -AllMatches
foreach ($hit in $hits) {
    $rel = $hit.Path.Substring($Root.Length + 1).Replace('\', '/')
    foreach ($m in $hit.Matches) {
        $ref = $m.Groups[1].Value
        if ($ref.Contains('...') -or $ref -notmatch $objectPath) { continue }
        $codeChecked++
        if (-not $paths.Contains($ref)) { Add-Miss 'code' "$($rel):$($hit.LineNumber)" $ref (Get-PathMiss $ref) }
    }
}

$docChecked = 0
$docs = Get-ChildItem (Join-Path $Root 'docs\systems') -Filter '*.md' | Where-Object { $_.Name -ne '_TEMPLATE.md' }
foreach ($doc in $docs) {
    $rel = 'docs/systems/' + $doc.Name; $n = 0; $fence = $false
    foreach ($line in [System.IO.File]::ReadLines($doc.FullName)) {
        $n++
        if ($line.TrimStart().StartsWith('```')) { $fence = -not $fence; continue }
        if ($fence -or $line.IndexOf('`') -lt 0) { continue }
        $parts = $line.Split('`')
        for ($i = 1; $i -lt $parts.Count - 1; $i += 2) {
            $span = ($parts[$i].Trim() -replace '\(.*\)$', '').Trim()
            if ($span.Contains('...') -or $span.Contains([char]0x2026) -or $span -match '(^|\.)Class:Function$') { continue }
            if ($span -match $objectPath) {
                $docChecked++
                if (-not $paths.Contains($span)) { Add-Miss 'doc' "${rel}:$n" $span (Get-PathMiss $span) }
            }
            elseif ($span -match '^([A-Za-z_]\w*):([A-Za-z_][\w ]*)$') {
                $docChecked++
                $why = Test-ShortRef $Matches[1] $Matches[2].Trim()
                if ($why) { Add-Miss 'doc' "${rel}:$n" $span $why }
            }
        }
    }
}

$codeMiss = @($results | Where-Object Kind -eq 'code').Count
$docMiss = $results.Count - $codeMiss
foreach ($r in $results) {
    $fails = $r.Kind -eq 'code' -or $Strict
    if ($Quiet -and -not $fails) { continue }
    $tag, $color = if ($fails) { 'FAIL', 'Red' } else { 'WARN', 'Yellow' }
    Write-Host ("{0}  {1}  {2}  ({3})" -f $tag, $r.Where, $r.Ref, $r.Why) -ForegroundColor $color
}

$failed = $codeMiss -gt 0 -or ($Strict -and $docMiss -gt 0)
if (-not $Quiet -or $failed) {
    $shown = $dumpFiles | ForEach-Object { if ($_.StartsWith($Root + '\')) { $_.Substring($Root.Length + 1) } else { $_ } }
    Write-Host ("dumps: {0}, {1} ({2:N1} s)" -f ($shown -join ', '), $(if ($NoTraces) { 'traces left out' } else { "plus $traced paths from traces" }), $loadTime)
    Write-Host ("checked {0} code paths ({1} missing) and {2} doc refs ({3} missing) in {4:N1} s" -f
        $codeChecked, $codeMiss, $docChecked, $docMiss, $watch.Elapsed.TotalSeconds)
}
if ($failed) { exit 1 }
exit 0
