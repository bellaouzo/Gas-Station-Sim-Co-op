<#
.SYNOPSIS
  Check that the byte patterns the mod scans the game's exe for still match once, without starting the game.
.DESCRIPTION
  Reads k_pattern from each listed source file, scans the .text section of GSS2-Win64-Shipping.exe
  the way the mod does, and prints where it matched. The exe is only read.
  Exits 1 when a pattern matches no place or more than one.
.EXAMPLE
  .\scripts\check-exe.ps1
#>
param(
    [string] $GameDir,
    [string] $Root = (Join-Path $PSScriptRoot '..')
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'lib\GamePaths.ps1')
$GameDir = Get-GameDir $GameDir
$Root = (Resolve-Path $Root).Path
$exe = Join-Path $GameDir 'GSS2\Binaries\Win64\GSS2-Win64-Shipping.exe'
$patterns = [ordered]@{ 'AWashableCarMesh::ApplyBrushWashes' = 'mod/GSSCoop/src/game/maintenance/BrushWashHook.cpp' }

Add-Type -TypeDefinition @'
public static class PatternScan {
    // Offsets of every match, stopping at max.
    public static int[] Find(byte[] data, int start, int length, byte[] bytes, bool[] known, int max) {
        var hits = new System.Collections.Generic.List<int>();
        int first = System.Array.IndexOf(known, true);
        for (int i = start; i + bytes.Length <= start + length && hits.Count < max; i++) {
            if (data[i + first] != bytes[first]) continue;
            bool ok = true;
            for (int j = 0; j < bytes.Length && ok; j++) ok = !known[j] || data[i + j] == bytes[j];
            if (ok) hits.Add(i);
        }
        return hits.ToArray();
    }
}
'@

# The section's file offset, size and RVA, from the PE headers.
function Get-Section([byte[]] $image, [string] $name) {
    $pe = [BitConverter]::ToInt32($image, 0x3C)
    $count = [BitConverter]::ToUInt16($image, $pe + 6)
    $table = $pe + 24 + [BitConverter]::ToUInt16($image, $pe + 20)
    for ($i = 0; $i -lt $count; $i++) {
        $at = $table + 40 * $i
        if ([Text.Encoding]::ASCII.GetString($image, $at, 8).TrimEnd([char]0) -ne $name) { continue }
        $virtualSize = [BitConverter]::ToInt32($image, $at + 8)
        $rawSize = [BitConverter]::ToInt32($image, $at + 16)
        return [pscustomobject]@{ Rva = [BitConverter]::ToInt32($image, $at + 12); Offset = [BitConverter]::ToInt32($image, $at + 20); Size = [Math]::Min($virtualSize, $rawSize) }
    }
    throw "$exe has no $name section"
}

$image = [IO.File]::ReadAllBytes($exe)
$text = Get-Section $image '.text'
$bad = 0
foreach ($what in $patterns.Keys) {
    $source = [IO.File]::ReadAllText((Join-Path $Root $patterns[$what]))
    $decl = [regex]::Match($source, 'k_pattern\s*=\s*((?:"[^"]*"\s*)+);')
    if (-not $decl.Success) { Write-Host "FAIL  $what  no k_pattern in $($patterns[$what])" -ForegroundColor Red; $bad++; continue }
    $tokens = (([regex]::Matches($decl.Groups[1].Value, '"([^"]*)"') | ForEach-Object { $_.Groups[1].Value }) -join '').Split(' ', [StringSplitOptions]::RemoveEmptyEntries)
    $bytes = [byte[]]($tokens | ForEach-Object { if ($_ -match '^\?\??$') { 0 } else { [Convert]::ToByte($_, 16) } })
    $known = [bool[]]($tokens | ForEach-Object { $_ -notmatch '^\?\??$' })
    $hits = [PatternScan]::Find($image, $text.Offset, $text.Size, $bytes, $known, 2)
    if ($hits.Count -eq 1) {
        Write-Host ("OK    {0}  matches once, at base + 0x{1:x}" -f $what, ($hits[0] - $text.Offset + $text.Rva)) -ForegroundColor Green
        continue
    }
    $why = if ($hits.Count -eq 0) { 'matches no place' } else { 'matches more than one place' }
    Write-Host "FAIL  $what  $why; the mod leaves it off (docs/GAME-UPDATE.md)" -ForegroundColor Red
    $bad++
}
Write-Host ("{0}: {1} pattern(s), {2} failed" -f $exe, $patterns.Count, $bad)
if ($bad) { exit 1 }
exit 0
