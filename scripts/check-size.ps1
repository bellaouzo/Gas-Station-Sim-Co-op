<#
.SYNOPSIS
  Check file sizes against docs/CONVENTIONS.md section 2 (non-blank lines).
.DESCRIPTION
  Exits 1 on any FAIL. Exceptions go in scripts/size-allowlist.txt as "relative/path<TAB>reason".
  Paths after the options check only those files (relative to the root), as the pre-commit hook does with
  the staged ones.
#>
[CmdletBinding(PositionalBinding = $false)]
param(
    [string] $Root,
    [Parameter(ValueFromRemainingArguments = $true)] [string[]] $Paths
)
$ErrorActionPreference = 'Stop'
# An advanced script's parameter defaults can't see $PSScriptRoot in Windows PowerShell 5.1.
if (-not $Root) { $Root = Join-Path $PSScriptRoot '..' }
$Root = (Resolve-Path $Root).Path

# @(warn, fail) per extension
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
# The excluded folders are left out before recursing; build/ and external/ hold most of the files.
$files = if ($PSBoundParameters.ContainsKey('Paths')) {
    @($Paths | ForEach-Object { Join-Path $Root $_ } | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } |
        ForEach-Object { Get-Item -LiteralPath $_ })
} else {
    @(Get-ChildItem $Root -File) + @(Get-ChildItem $Root -Directory | Where-Object { $excludeDirs -notcontains $_.Name } |
        ForEach-Object { Get-ChildItem $_.FullName -Recurse -File })
}
$files = $files | Where-Object {
    $rel = $_.FullName.Substring($Root.Length + 1)
    $top = ($rel -split '[\\/]')[0]
    $limits.ContainsKey($_.Extension.ToLower()) -and ($excludeDirs -notcontains $top)
}
foreach ($f in $files) {
    $rel = $f.FullName.Substring($Root.Length + 1).Replace('\', '/')
    $w, $x = $limits[$f.Extension.ToLower()]
    $n = 0
    foreach ($line in [IO.File]::ReadAllLines($f.FullName)) { if ($line.Trim() -ne '') { $n++ } }
    $checked++
    if ($allow.ContainsKey($rel)) { continue }
    if ($n -gt $x) { Write-Host ("FAIL  {0,5} > {1,4}  {2}" -f $n, $x, $rel) -ForegroundColor Red; $fail++ }
    elseif ($n -gt $w) { Write-Host ("WARN  {0,5} > {1,4}  {2}" -f $n, $w, $rel) -ForegroundColor Yellow; $warn++ }
}

Write-Host ("checked {0} files: {1} warn, {2} fail, {3} allowlisted" -f $checked, $warn, $fail, $allow.Count)
if ($fail -gt 0) { exit 1 }
