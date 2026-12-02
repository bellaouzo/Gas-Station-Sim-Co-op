<#
.SYNOPSIS
  Make the game's network driver use plain IP instead of EOS P2P (needed for direct-IP co-op).
.DESCRIPTION
  The game ships NetDriverEOS with bIsUsingP2PSockets=true, and P2P listen needs an EOS login
  the game never does, so `open <map>?listen` drops back to the menu. With it False,
  NetDriverEOS passes through to IpNetDriver. Writes the per-user Engine.ini override, so
  close the game first (it rewrites that file on exit).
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
