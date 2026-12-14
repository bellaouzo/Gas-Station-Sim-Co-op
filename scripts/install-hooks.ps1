<#
.SYNOPSIS
  Turns on the repo's git hooks in scripts/hooks for this clone. Optional.
.DESCRIPTION
  The pre-commit hook runs check-size.ps1 on the staged files and blocks the commit on a FAIL; a WARN passes.
  It sets core.hooksPath to scripts/hooks, which every worktree of the clone shares, so a hook change in the
  repo applies without reinstalling. -Remove unsets it. While it is set, hooks in .git/hooks don't run.
#>
param([switch] $Remove)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

if ($Remove) {
    git -C $root config --unset core.hooksPath
    Write-Host 'git hooks off: core.hooksPath unset'
    return
}

$common = git -C $root rev-parse --path-format=absolute --git-common-dir
$old = @(Get-ChildItem (Join-Path $common 'hooks') -File -ErrorAction SilentlyContinue | Where-Object Extension -ne '.sample')
foreach ($h in $old) { Write-Host "WARN  .git/hooks/$($h.Name) stops running while core.hooksPath is set" -ForegroundColor Yellow }

git -C $root config core.hooksPath scripts/hooks
if ($LASTEXITCODE -ne 0) { throw 'git config core.hooksPath failed' }
Write-Host 'git hooks on: core.hooksPath = scripts/hooks (pre-commit runs check-size.ps1 on staged files)'
