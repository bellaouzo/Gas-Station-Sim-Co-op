<#
.SYNOPSIS
  Compare two GSSTracer traces: which functions ran in only one of them, and which ran a different number of times.
.DESCRIPTION
  Reads the "# summary" block of each trace (count and path per function) and compares them as sets
  with counts. A trace without a summary (the game closed while recording) is counted from its call lines.
  -Loose drops the number at the end of function names and the GUID after event names before
  comparing, so K2Node_InputActionEvent_8 and _14, or OnCompleted_<guid> of two compiles, count as one.
  -Calls compares the call lines instead: the time and indent are dropped, and so are the suffixes
  -Loose drops plus the number at the end of each instance name. The arguments are kept, so the same
  call with other values differs.
  -Match keeps only paths that match a regex. -Counts lists only the functions in both whose counts differ.
  Exits 0 when the traces match, 1 when they differ.
.EXAMPLE
  .\scripts\trace-diff.ps1 research\traces\host.log research\traces\client.log
  .\scripts\trace-diff.ps1 a.log b.log -Loose -Match 'Fuel'
  .\scripts\trace-diff.ps1 a.log b.log -Calls -Match ':AddMoney'
#>
param(
    [Parameter(Mandatory, Position = 0)] [string] $A,
    [Parameter(Mandatory, Position = 1)] [string] $B,
    [switch] $Loose,
    [switch] $Calls,
    [string] $Match,
    [switch] $Counts
)
$ErrorActionPreference = 'Stop'

# The 32-digit GUID after Blueprint event names, a number at the end of a function name (K2Node_..._8)
# and at the end of an instance name (<GoToCash_C/GoToCash_C_2147479747>). Class names keep theirs.
function Remove-Suffixes([string] $text) {
    $text = $text -replace '_[0-9A-F]{32}\b', ''
    $text = $text -replace '(:[^:(<\s]+?)_\d+(?=\(|\s|$)', '$1'
    $text -replace '_\d+>', '>'
}

# A call line: "   12.345 S       /Game/X.X_C:Func(args)  <Class/Instance>"
$callLine = '^\s*\d+\.\d+ [SNE] +(\S.*)$'

function Read-Trace([string] $path) {
    $counts = @{}
    $summary = $false; $sawSummary = $false; $lines = 0
    foreach ($line in [IO.File]::ReadLines((Resolve-Path $path).Path)) {
        if ($line.StartsWith('# summary:')) { $summary = $true; $sawSummary = $true; continue }
        if ($Calls) {
            if ($line -notmatch $callLine -or $Matches[1].StartsWith('(muted')) { continue }
            $key = Remove-Suffixes $Matches[1]
            $n = 1
        }
        elseif ($summary) {
            if ($line -notmatch '^#\s+-?\d+\.\d+\s+(\d+) (.+)$') { continue }
            $key = $Matches[2]; $n = [int]$Matches[1]
            if ($Loose) { $key = Remove-Suffixes $key }
        }
        else {
            if ($line -notmatch $callLine -or $Matches[1].StartsWith('(muted')) { continue }
            $lines++
            continue
        }
        if ($Match -and $key -notmatch $Match) { continue }
        $counts[$key] = $counts[$key] + $n
    }
    if (-not $Calls -and -not $sawSummary) {
        Write-Host "WARN  $path has no summary (the game closed while recording); counting its $lines call lines" -ForegroundColor Yellow
        foreach ($line in [IO.File]::ReadLines((Resolve-Path $path).Path)) {
            if ($line -notmatch $callLine -or $Matches[1].StartsWith('(muted')) { continue }
            $key = $Matches[1] -replace '\(.*$' -replace '\s+<.*$'
            if ($Loose) { $key = Remove-Suffixes $key }
            if ($Match -and $key -notmatch $Match) { continue }
            $counts[$key] = $counts[$key] + 1
        }
    }
    $counts
}

function Write-Header([string] $label, [string] $path, $counts) {
    $head = @(Get-Content -LiteralPath $path -TotalCount 1) -join ''
    $total = 0; foreach ($v in $counts.Values) { $total += $v }
    Write-Host ("{0}: {1}  ({2} {3}, {4} calls)" -f $label, $path, $counts.Count, $(if ($Calls) { 'distinct calls' } else { 'functions' }), $total)
    if ($head.StartsWith('# GSSTracer ') -and $head -match 'game build') { Write-Host "   $($head.Substring(2))" }
}

$left = Read-Trace $A
$right = Read-Trace $B
Write-Header 'A' $A $left
Write-Header 'B' $B $right

$onlyA = @($left.Keys | Where-Object { -not $right.ContainsKey($_) } | Sort-Object)
$onlyB = @($right.Keys | Where-Object { -not $left.ContainsKey($_) } | Sort-Object)
$diff = @($left.Keys | Where-Object { $right.ContainsKey($_) -and $right[$_] -ne $left[$_] } | Sort-Object)

function Write-List([string] $title, [string[]] $keys, $counts) {
    if (-not $keys) { return }
    Write-Host ''
    Write-Host "$title ($($keys.Count))" -ForegroundColor Yellow
    foreach ($k in $keys) { Write-Host ("{0,8}  {1}" -f $counts[$k], $k) }
}

if (-not $Counts) {
    Write-List 'only in A' $onlyA $left
    Write-List 'only in B' $onlyB $right
}
if ($diff) {
    Write-Host ''
    Write-Host "count differs ($($diff.Count)): A, B, path" -ForegroundColor Yellow
    foreach ($k in $diff) { Write-Host ("{0,8} {1,8}  {2}" -f $left[$k], $right[$k], $k) }
}
$same = @($left.Keys | Where-Object { $right.ContainsKey($_) -and $right[$_] -eq $left[$_] }).Count
Write-Host ''
Write-Host ("{0} the same, {1} only in A, {2} only in B, {3} with other counts" -f $same, $onlyA.Count, $onlyB.Count, $diff.Count)
if ($onlyA.Count -or $onlyB.Count -or $diff.Count) { exit 1 }
exit 0
