<#
.SYNOPSIS
  Check saved GSSCoop logs for what breaks on a new game build.
.DESCRIPTION
  FAIL on layout errors and warnings, [hooks] errors, native (/Script/) hooks that never resolved,
  Shift+F6 "hook pending" lines for native hooks after a save loaded, [carwash] warnings and [steam]
  warnings ("Steam not ready yet" only when Steam never came up). Blueprint hooks still pending after
  the save loaded are WARN, since many Blueprints only load when the game needs them.
  smoke-test.ps1 runs the same checks on its two logs and prints the failures. Exits 1 on any FAIL. -Quiet prints failures only.
.EXAMPLE
  .\scripts\check-log.ps1 'D:\...\ue4ss\Mods\GSSCoop\logs\gsscoop-host-20261214-012751.log'
  .\scripts\check-log.ps1 (Get-ChildItem '<Win64>\ue4ss\Mods\GSSCoop\logs\*.log')
#>
param(
    [Parameter(Mandatory = $true, Position = 0, ValueFromRemainingArguments = $true)] [string[]] $Path,
    [switch] $Quiet
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'lib\CoopLogs.ps1')
. (Join-Path $PSScriptRoot 'lib\LogChecks.ps1')

$fails = 0
foreach ($p in $Path) {
    foreach ($file in Get-Item $p) {
        Write-Host $file.FullName
        $fails += Show-CoopLogChecks $file.Name @(Read-CoopLog $file.FullName) -Quiet:$Quiet
    }
}
if ($fails -gt 0) { Write-Host "FAIL: $fails problem(s)" -ForegroundColor Red; exit 1 }
Write-Host 'PASS' -ForegroundColor Green
exit 0
