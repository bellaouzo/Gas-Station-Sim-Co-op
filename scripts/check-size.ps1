<#
.SYNOPSIS
  Check file sizes against docs/CONVENTIONS.md section 2 (non-blank lines).
.DESCRIPTION
  Prints WARN/FAIL per file and exits 1 if anything FAILs.
  Exceptions: scripts/size-allowlist.txt, one "relative/path<TAB>reason" per line.
  Run after every large change (see CONVENTIONS.md).
#>
param([string] $Root = (Join-Path $PSScriptRoot '..'))
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path $Root).Path

# extension -> @(warn, fail)
$limits = @{
    '.cpp' = @(400, 800); '.h' = @(250, 500); '.hpp' = @(250, 500)
    '.lua' = @(300, 600); '.ps1' = @(200, 400); '.md' = @(400, 800)
}
$excludeDirs = @('external', 'build', 'out', 'research', 'tools', '.git', '.vs')

$allow = @{}
$allowFile = Join-Path $PSScriptRoot 'size-allowlist.txt'
if (Test-Path $allowFile) {
    foreach ($line in Get-Content $allowFile) {
        if ($line -match '^\s*(#|$)') { continue }
        $path, $reason = $line -split "`t", 2
        $allow[$path.Trim().Replace('\', '/')] = $reason
    }
}

$warn = 0; $fail = 0; $checked = 0
$files = Get-ChildItem $Root -Recurse -File | Where-Object {
    $rel = $_.FullName.Substring($Root.Length + 1)
    $top = ($rel -split '[\\/]')[0]
    $limits.ContainsKey($_.Extension.ToLower()) -and ($excludeDirs -notcontains $top)
}
foreach ($f in $files) {
    $rel = $f.FullName.Substring($Root.Length + 1).Replace('\', '/')
    $w, $x = $limits[$f.Extension.ToLower()]
    $n = @(Get-Content $f.FullName | Where-Object { $_.Trim() -ne '' }).Count
    $checked++
    if ($allow.ContainsKey($rel)) { continue }
    if ($n -gt $x) { Write-Host ("FAIL  {0,5} > {1,4}  {2}" -f $n, $x, $rel) -ForegroundColor Red; $fail++ }
    elseif ($n -gt $w) { Write-Host ("WARN  {0,5} > {1,4}  {2}" -f $n, $w, $rel) -ForegroundColor Yellow; $warn++ }
}

Write-Host ("checked {0} files: {1} warn, {2} fail, {3} allowlisted" -f $checked, $warn, $fail, $allow.Count)
if ($fail -gt 0) { exit 1 }
