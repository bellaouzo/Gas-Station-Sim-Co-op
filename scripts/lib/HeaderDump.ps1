# Reading UE4SS's CXX header dump and object dump, for find-class.ps1.

$script:headerLines = @{}

# Every "class X : public Y", "struct X" and "enum class X" in a CXXHeaderDump folder: name to its file,
# line (0-based) and parent. The first declaration of a name wins.
function Read-HeaderIndex([string] $dir) {
    $index = @{}
    foreach ($file in Get-ChildItem $dir -Filter '*.hpp') {
        $lines = [IO.File]::ReadAllLines($file.FullName)
        $script:headerLines[$file.FullName] = $lines
        for ($i = 0; $i -lt $lines.Length; $i++) {
            $l = $lines[$i]
            if (-not ($l.StartsWith('class ') -or $l.StartsWith('struct ') -or $l.StartsWith('enum '))) { continue }
            if ($l -notmatch '^(?:class|struct|enum class|enum) (\w+)(?: : public (\w+))?') { continue }
            if (-not $index.ContainsKey($Matches[1])) {
                $index[$Matches[1]] = [pscustomobject]@{ File = $file.FullName; Line = $i; Parent = $Matches[2] }
            }
        }
    }
    $index
}

# The name, then its parent, then that one's parent, as far as the dump knows them.
function Get-ParentChain($index, [string] $name) {
    $seen = @{}
    while ($name -and -not $seen.ContainsKey($name)) {
        $seen[$name] = $true
        $name
        $name = if ($index.ContainsKey($name)) { $index[$name].Parent } else { $null }
    }
}

function Write-HeaderBlock($entry) {
    $lines = $script:headerLines[$entry.File]
    for ($i = $entry.Line; $i -lt $lines.Length; $i++) {
        Write-Host $lines[$i]
        if ($lines[$i].StartsWith('};')) { break }
    }
}

# Functions in the object dumps whose path contains $text, each with its parameters. $classes, when not
# empty, keeps only functions of those classes. The first dump that has a path wins.
function Find-DumpFunctions([string[]] $dirs, [string] $text, [string[]] $classes) {
    $ic = [StringComparison]::OrdinalIgnoreCase
    $fnTypes = @('Function', 'DelegateFunction', 'SparseDelegateFunction')
    $functions = [ordered]@{}
    $params = @{}
    foreach ($dir in $dirs) {
        $dump = Join-Path $dir 'UE4SS_ObjectDump.txt'
        if (-not (Test-Path $dump)) { continue }
        # Line format: [addr] Type /Path/Pkg.Class:Function[:Param] [o: offset] [n: ..] ...
        foreach ($line in [IO.File]::ReadLines($dump)) {
            if ($line.IndexOf($text, $ic) -lt 0 -or $line.Length -lt 20 -or $line[0] -ne '[') { continue }
            $typeEnd = $line.IndexOf(' ', 19)
            if ($typeEnd -lt 0) { continue }
            $type = $line.Substring(19, $typeEnd - 19)
            $pathEnd = $line.IndexOf(' [', $typeEnd)
            if ($pathEnd -lt 0) { $pathEnd = $line.Length }
            if ($pathEnd -le $typeEnd) { continue }   # enum values have no path
            $path = $line.Substring($typeEnd + 1, $pathEnd - $typeEnd - 1)
            $colon = $path.IndexOf(':')
            if ($colon -lt 0) { continue }
            if ($fnTypes -contains $type) {
                if ($path.IndexOf($text, $ic) -lt 0) { continue }
                $class = $path.Substring(0, $colon) -replace '^.*\.'
                if ($classes -and $classes -notcontains $class) { continue }
                if (-not $functions.Contains($path)) { $functions[$path] = $true }
            }
            elseif ($type.EndsWith('Property') -and $path.IndexOf(':', $colon + 1) -gt 0) {
                $owner = $path.Substring(0, $path.LastIndexOf(':'))
                $offset = if ($line -match '\[o: ([0-9A-Fa-f]+)\]') { '0x' + $Matches[1].PadLeft(4, '0') } else { '?' }
                if (-not $params.ContainsKey($owner)) { $params[$owner] = [ordered]@{} }
                $param = $path.Substring($owner.Length + 1)
                if (-not $params[$owner].Contains($param)) { $params[$owner][$param] = "$offset  $type  $param" }
            }
        }
    }
    foreach ($path in $functions.Keys | Sort-Object) {
        $list = if ($params.ContainsKey($path)) { @($params[$path].Values) } else { @() }
        [pscustomobject]@{ Path = $path; Params = $list }
    }
}
