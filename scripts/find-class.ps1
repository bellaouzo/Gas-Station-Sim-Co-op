<#
.SYNOPSIS
  Print a class, struct or enum from the UE4SS CXX header dump, or find functions in the object dump.
.DESCRIPTION
  <Name> may be the dump's name (AWashableCarMesh), the name without its U/A/F/I prefix or _C
  (WashableCarMesh, 00_Mask), or an object path (/Script/GSS2.WashableCarMesh, /Game/X/Y.Y_C:Func).
  It prints where the block is, its parent chain, and the block with every field's offset and size
  and every function. -Parents prints each parent's block too.
  -Fn <text> lists every function in the object dump whose path contains the text (any case), with
  its parameters. With a <Name> too, only that class's functions.
  Without -Dump it reads the newest build under research\dumps, the -full dump first; -Dump takes a
  dump folder or a build ID. Exits 1 when nothing is found.
.EXAMPLE
  .\scripts\find-class.ps1 WashableCarMesh
  .\scripts\find-class.ps1 00_Mask -Parents
  .\scripts\find-class.ps1 -Fn AddMoney
  .\scripts\find-class.ps1 TaskBase -Fn Finish
#>
param(
    [Parameter(Position = 0)] [string] $Name,
    [string] $Fn,
    [switch] $Parents,
    [string] $Dump,
    [string] $Root = (Join-Path $PSScriptRoot '..')
)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path $Root).Path
. (Join-Path $PSScriptRoot 'lib\Dumps.ps1')
. (Join-Path $PSScriptRoot 'lib\HeaderDump.ps1')
if (-not $Name -and -not $Fn) { throw 'Give a class name, -Fn <text>, or both.' }

if ($Dump) {
    $dir = if (Test-Path $Dump) { (Resolve-Path $Dump).Path } else {
        @("build-$Dump-full", "build-$Dump") | ForEach-Object { Join-Path $Root "research\dumps\$_" } |
            Where-Object { Test-Path $_ } | Select-Object -First 1
    }
    if (-not $dir) { throw "no dump folder for '$Dump' under research\dumps" }
    $dumpDirs = @($dir)
}
else {
    $build = @(Get-DumpBuilds $Root) | Select-Object -First 1
    if (-not $build) { throw 'No dumps under research\dumps. Run scripts\dump-game.ps1, or pass -Dump.' }
    $dumpDirs = @($build.Dirs)
}

function Get-Shown([string] $path) { if ($path.StartsWith($Root + '\')) { $path.Substring($Root.Length + 1) } else { $path } }

# The names the dump may use for what was typed.
function Get-Candidates([string] $typed) {
    $n = $typed
    if ($n.Contains('/')) { $n = ($n -replace ':.*$') -replace '^.*\.' }
    $bare = if ($n -cmatch '^[UAFIE][A-Z0-9]') { $n.Substring(1) } else { $n }
    $names = foreach ($b in @($n, $bare) | Select-Object -Unique) {
        foreach ($p in '', 'U', 'A', 'F', 'I', 'E') { "$p$b"; "$($p)$($b)_C" }
    }
    @($names | Select-Object -Unique)
}

$found = 0
if ($Name -and -not $Fn) {
    $candidates = Get-Candidates $Name
    foreach ($dir in $dumpDirs) {
        $headers = Join-Path $dir 'CXXHeaderDump'
        if (-not (Test-Path $headers)) { continue }
        $index = Read-HeaderIndex $headers
        $hit = $candidates | Where-Object { $index.ContainsKey($_) } | Select-Object -First 1
        if (-not $hit) { continue }
        $chain = @(Get-ParentChain $index $hit)
        Write-Host ("{0}  ({1}:{2})" -f $hit, (Get-Shown $index[$hit].File), ($index[$hit].Line + 1)) -ForegroundColor Cyan
        if ($chain.Count -gt 1) { Write-Host ('parents: ' + ($chain -join ' : ')) }
        Write-Host ''
        Write-HeaderBlock $index[$hit]
        if ($Parents) {
            foreach ($p in $chain | Select-Object -Skip 1) {
                if (-not $index.ContainsKey($p)) { continue }
                Write-Host ''
                Write-Host ("{0}  ({1}:{2})" -f $p, (Get-Shown $index[$p].File), ($index[$p].Line + 1)) -ForegroundColor Cyan
                Write-HeaderBlock $index[$p]
            }
        }
        $found++
        break
    }
    if (-not $found) {
        Write-Host "No class, struct or enum named $Name in $((($dumpDirs | ForEach-Object { Get-Shown $_ }) -join ', '))" -ForegroundColor Yellow
        $index = Read-HeaderIndex (Join-Path $dumpDirs[0] 'CXXHeaderDump')
        $like = @($index.Keys | Where-Object { $_.IndexOf($Name, [StringComparison]::OrdinalIgnoreCase) -ge 0 } | Sort-Object | Select-Object -First 20)
        if ($like) { Write-Host ('Names containing it: ' + ($like -join ', ')) }
    }
}

if ($Fn) {
    $classes = if ($Name) { Get-Candidates $Name } else { @() }
    $functions = Find-DumpFunctions $dumpDirs $Fn $classes
    foreach ($f in $functions) {
        Write-Host $f.Path -ForegroundColor Cyan
        foreach ($p in $f.Params) { Write-Host "    $p" }
    }
    $found += $functions.Count
    Write-Host ("{0} function(s) in {1}" -f $functions.Count, (($dumpDirs | ForEach-Object { Get-Shown $_ }) -join ', '))
}
if (-not $found) { exit 1 }
exit 0
