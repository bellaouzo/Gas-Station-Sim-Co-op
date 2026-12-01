<#
.SYNOPSIS
  Make the game's network driver use plain IP instead of EOS P2P (needed for direct-IP co-op).
.DESCRIPTION
  The game's DefaultEngine.ini uses OnlineSubsystemEOS.NetDriverEOS with bIsUsingP2PSockets=true.
  P2P listen needs an EOS login the game never does, so `open <map>?listen` fails and the game
  falls back to the main menu. With bIsUsingP2PSockets=False, NetDriverEOS passes through to
  IpNetDriver for both listen and connect.

  This edits the per-user override file %LOCALAPPDATA%\GSS2\Saved\Config\WindowsNoEditor\Engine.ini.
  Close the game first, because it rewrites this file on exit.
.EXAMPLE
  .\scripts\net-override.ps1            # apply
  .\scripts\net-override.ps1 -Remove    # undo
#>
param([switch] $Remove)
$ErrorActionPreference = 'Stop'

if (Get-Process -Name 'GSS2*' -ErrorAction SilentlyContinue) { throw 'Close the game first (it rewrites Engine.ini on exit).' }

$ini = Join-Path $env:LOCALAPPDATA 'GSS2\Saved\Config\WindowsNoEditor\Engine.ini'
$section = '[/Script/OnlineSubsystemEOS.NetDriverEOS]'
$lines = if (Test-Path $ini) { [System.Collections.Generic.List[string]](Get-Content $ini) } else { [System.Collections.Generic.List[string]]::new() }

# Drop any existing copy of the section (header up to the next header).
$out = [System.Collections.Generic.List[string]]::new()
$skip = $false
foreach ($l in $lines) {
    if ($l.Trim() -eq $section) { $skip = $true; continue }
    if ($skip -and $l.TrimStart().StartsWith('[')) { $skip = $false }
    if (-not $skip) { $out.Add($l) }
}
while ($out.Count -gt 0 -and $out[$out.Count - 1].Trim() -eq '') { $out.RemoveAt($out.Count - 1) }

if (-not $Remove) {
    $out.Add('')
    $out.Add($section)
    $out.Add('bIsUsingP2PSockets=False')
}

New-Item -ItemType Directory -Force (Split-Path $ini) | Out-Null
Set-Content -Path $ini -Value $out -Encoding ascii
Write-Host ("{0} net override in {1}" -f $(if ($Remove) { 'Removed' } else { 'Applied' }), $ini)
