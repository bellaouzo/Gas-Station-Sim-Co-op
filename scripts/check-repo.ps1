<#
.SYNOPSIS
  Repo consistency checks beyond file size: versions, the game build, the protocol table, CMake source lists,
  include layering, build-speed rules, banned characters, README settings, line endings and clang-format.
.DESCRIPTION
  Exits 1 on any FAIL. Commit messages already on origin/main are WARN and only fail with -Strict.
  -NoFormat skips clang-format (the slowest check). The installed game build is read from the
  appmanifest two folders above -GameDir; it is only a WARN when it isn't in the README table.
#>
param([switch] $Strict, [switch] $NoFormat, [string] $Root = (Join-Path $PSScriptRoot '..'), [string] $GameDir)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'lib\GamePaths.ps1'); $GameDir = Get-GameDir $GameDir
$Root = (Resolve-Path $Root).Path
$script:warns = 0; $script:fails = 0

function Write-Ok([string] $text) { Write-Host "OK    $text" -ForegroundColor Green }
function Write-Warn([string] $text) { Write-Host "WARN  $text" -ForegroundColor Yellow; $script:warns++ }
function Write-Fail([string] $text) { Write-Host "FAIL  $text" -ForegroundColor Red; $script:fails++ }
function Read-Text([string] $rel) { [IO.File]::ReadAllText((Join-Path $Root $rel)) }
function Get-Rel([string] $full) { $full.Substring($Root.Length + 1).Replace('\', '/') }

function Find-Value([string] $text, [string] $pattern, [string] $what) {
    $m = [regex]::Match($text, $pattern, 'Multiline')
    if ($m.Success) { $m.Groups[1].Value.Trim() } else { Write-Fail "can't find $what" }
}

# Native tools write to stderr; under 'Stop' PowerShell 5.1 would throw on that.
function Invoke-Tool([string] $exe, [string[]] $toolArgs) {
    $ErrorActionPreference = 'Continue'
    $enc = [Console]::OutputEncoding
    [Console]::OutputEncoding = [Text.Encoding]::UTF8
    try { & $exe @toolArgs 2>&1 | ForEach-Object { "$_" } } finally { [Console]::OutputEncoding = $enc }
}
function Invoke-Git([string[]] $gitArgs) { Invoke-Tool 'git' (@('-C', $Root, '-c', 'core.quotepath=off') + $gitArgs) }

function Test-Same([string] $what, [hashtable] $found) {
    $values = @($found.Values | Where-Object { $_ } | Sort-Object -Unique)
    if ($values.Count -eq 1) { Write-Ok "$what $($values[0]) everywhere"; return }
    Write-Fail ("$what differs: " + (($found.Keys | Sort-Object | ForEach-Object { "$_ $($found[$_])" }) -join ', '))
}

$versionH = Read-Text 'mod/GSSCoop/src/core/Version.h'
$readme = Read-Text 'README.md'
$protocol = Read-Text 'docs/protocol.md'
# A "main (unreleased)" first row carries a protocol bump made since the last release; the mod version
# then comes from the first released row.
$table = [regex]::Match($readme, '(?m)^\| GSSCoop \|.*\r?\n\|[-| ]+\r?\n((?:\|.*\r?\n?)+)')
$compatRows = @([regex]::Matches($table.Groups[1].Value, '(?m)^\| *([^|]+?) *\|[^|]*\|[^|]*\| *(\d+) *\|'))
if (-not $compatRows.Count) { Write-Fail "can't find the README compatibility table" }
$compatProtocol = if ($compatRows.Count) { $compatRows[0].Groups[2].Value } else { '' }
$released = @($compatRows | Where-Object { $_.Groups[1].Value -notmatch '^main\b' })
$compatMod = if ($released.Count) { $released[0].Groups[1].Value } else { '' }

Test-Same 'protocol version' @{
    'Version.h' = Find-Value $versionH 'k_protocol_version\s*=\s*(\d+)' 'k_protocol_version'
    'README What syncs' = Find-Value $readme 'Current as of protocol (\d+)' 'README "Current as of protocol"'
    'README compatibility' = $compatProtocol
    'protocol.md' = Find-Value $protocol '\*\*Protocol version:\*\* *(\d+)' 'the protocol.md version line'
}
Test-Same 'mod version' @{
    'Version.h' = Find-Value $versionH 'k_mod_version\s*=\s*"([^"]+)"' 'k_mod_version'
    'README status' = Find-Value $readme '^\*\*Status: [^(]*\(([^)]+)\)' 'the README status line'
    'README compatibility' = $compatMod
    'GSSTracer' = Find-Value (Read-Text 'mod/GSSTracer/src/dllmain.cpp') 'ModVersion = STR\("([^"]+)"\)' 'the GSSTracer ModVersion'
}
. (Join-Path $PSScriptRoot 'lib\GameBuildChecks.ps1')
Test-GameBuildRefs $Root $readme $GameDir

# The message table in docs/protocol.md against enum MsgType.
$enum = [ordered]@{}
$body = Find-Value (Read-Text 'mod/GSSCoop/src/core/protocol/MsgType.h') '(?s)enum class MsgType[^{]*\{(.*?)\}' 'enum MsgType'
foreach ($m in [regex]::Matches("$body", '(\w+)\s*=\s*(\d+)')) { $enum[$m.Groups[1].Value] = [int]$m.Groups[2].Value }
$rows = @(); $inTable = $false
foreach ($line in $protocol -split '\r?\n') {
    if ($line -match '^\| Type \| Name \|') { $inTable = $true; continue }
    if (-not $inTable) { continue }
    if ($line -notmatch '^\|') { break }
    if ($line -match '^\| *(\d+) *\| *(\w+) *\|') { $rows += , @([int]$Matches[1], $Matches[2]) }
}
$bad = 0; $last = -1
foreach ($r in $rows) {
    if (-not $enum.Contains($r[1])) { Write-Fail "protocol.md: message $($r[0]) $($r[1]) isn't in MsgType.h"; $bad++ }
    elseif ($enum[$r[1]] -ne $r[0]) { Write-Fail "protocol.md: $($r[1]) is $($r[0]), MsgType.h says $($enum[$r[1]])"; $bad++ }
    if ($r[0] -le $last) { Write-Fail "protocol.md: message $($r[0]) comes after $last"; $bad++ }
    $last = $r[0]
}
foreach ($name in $enum.Keys) { if (@($rows | ForEach-Object { $_[1] }) -notcontains $name) { Write-Fail "MsgType.h: $name = $($enum[$name]) isn't in protocol.md"; $bad++ } }
if (-not $bad) { Write-Ok "protocol.md message table matches MsgType.h ($($rows.Count) messages)" }

# CMake source lists. Paths may use variables from set("...") lines of the same file.
function Get-CMakeSources([string] $dir) {
    $text = [IO.File]::ReadAllText((Join-Path $dir 'CMakeLists.txt'))
    $vars = @{ 'CMAKE_CURRENT_SOURCE_DIR' = $dir }
    foreach ($m in [regex]::Matches($text, 'set\((\w+)\s+"([^"]+)"\)')) { $vars[$m.Groups[1].Value] = $m.Groups[2].Value }
    $set = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach ($m in [regex]::Matches($text, '"?([\w${}/.-]+\.cpp)"?')) {
        $p = $m.Groups[1].Value
        for ($i = 0; $i -lt 5 -and $p.Contains('${'); $i++) { $p = [regex]::Replace($p, '\$\{(\w+)\}', { param($v) $vars[$v.Groups[1].Value] }) }
        if (-not [IO.Path]::IsPathRooted($p)) { $p = Join-Path $dir $p }
        [void]$set.Add([IO.Path]::GetFullPath($p))
    }
    , $set
}
$bad = 0; $lists = @{}
foreach ($cm in Get-ChildItem (Join-Path $Root 'mod') -Recurse -Filter 'CMakeLists.txt') {
    $dir = $cm.DirectoryName; $listed = Get-CMakeSources $dir; $lists[(Get-Rel $dir)] = $listed
    foreach ($f in Get-ChildItem $dir -Recurse -Filter '*.cpp') {
        if (-not $listed.Contains($f.FullName)) { Write-Fail "$(Get-Rel $f.FullName) isn't in $(Get-Rel $cm.FullName)"; $bad++ }
    }
    foreach ($p in $listed) { if (-not (Test-Path $p)) { Write-Fail "$(Get-Rel $cm.FullName) lists missing $p"; $bad++ } }
}
$tests = $lists['mod/tests']
$pure = @('core', 'net', 'platform') | ForEach-Object { Get-ChildItem (Join-Path $Root "mod/GSSCoop/src/$_") -Recurse -Filter '*.cpp' }
foreach ($f in $pure) { if (-not $tests.Contains($f.FullName)) { Write-Fail "$(Get-Rel $f.FullName) isn't in the tests build"; $bad++ } }
if (-not $bad) { Write-Ok "every .cpp is in its CMake list, and core/net/platform are all in the tests build" }

# Includes: UE4SS only in game/ and the dllmains; core includes only core; nothing below game includes game.
$ue4ss = '^(Unreal|Mod|DynamicOutput|File|Input|Helpers|LuaMadeSimple|SigScanner|Constructs|GUI|Timer|Function|Profiler|UE4SS[^/]*|imgui)(/|\.h)'
$testedTracer = @($tests | Where-Object { $_ -like '*\GSSTracer\*' } | ForEach-Object { [IO.Path]::GetFileNameWithoutExtension($_) })
$bad = 0
foreach ($f in Get-ChildItem (Join-Path $Root 'mod') -Recurse -Include '*.cpp', '*.h', '*.hpp') {
    $rel = Get-Rel $f.FullName
    $mayUse = $rel -like 'mod/GSSCoop/src/game/*' -or $rel -eq 'mod/GSSCoop/src/dllmain.cpp' -or
        ($rel -like 'mod/GSSTracer/src/*' -and $testedTracer -notcontains $f.BaseName)
    $layer = if ($rel -match '^mod/GSSCoop/src/(core|net|platform)/') { $Matches[1] } else { '' }
    $n = 0
    foreach ($line in [IO.File]::ReadLines($f.FullName)) {
        $n++
        if ($line -notmatch '^\s*#\s*include\s*[<"]([^>"]+)[>"]') { continue }
        $inc = $Matches[1]
        if (-not $mayUse -and $inc -match $ue4ss) { Write-Fail "${rel}:$n includes UE4SS header $inc"; $bad++ }
        elseif ($layer -and $inc -like 'game/*') { Write-Fail "${rel}:$n includes $inc from $layer/"; $bad++ }
        elseif ($layer -eq 'core' -and $inc.Contains('/') -and $inc -notlike 'core/*') { Write-Fail "${rel}:$n includes $inc from core/"; $bad++ }
        elseif ($inc -eq 'core/protocol/Protocol.h' -and $f.Extension -eq '.h' -and $rel -like 'mod/GSSCoop/src/*') {
            Write-Fail "${rel}:$n includes Protocol.h in a header; include the message headers it uses (BUILDING.md, Keeping builds fast)"; $bad++
        }
    }
}
if (-not $bad) { Write-Ok "UE4SS headers only in game/ and the dllmains, layers include downwards only, Protocol.h in no header" }

# MSBuild compiles files that share a name one at a time, after everything else.
$twins = @(Get-ChildItem (Join-Path $Root 'mod/GSSCoop/src') -Recurse -Filter '*.cpp' | Group-Object Name | Where-Object Count -gt 1)
foreach ($t in $twins) { Write-Fail "two files named $($t.Name): $(($t.Group | ForEach-Object { Get-Rel $_.FullName }) -join ', ')" }
if (-not $twins.Count) { Write-Ok "no two .cpp files in GSSCoop share a name" }

# A StaticFindObject miss walks every object in the game, so game code looks objects up through ObjectLookup.h.
$slow = @(Get-ChildItem (Join-Path $Root 'mod/GSSCoop/src/game') -Recurse -Include '*.cpp', '*.h' | Where-Object Name -notlike 'ObjectLookup.*' |
    Select-String -Pattern 'UObjectGlobals::(StaticFindObject|FindAllOf|FindFirstOf)\b')
foreach ($m in $slow) { Write-Fail "$(Get-Rel $m.Path):$($m.LineNumber) calls UObjectGlobals::$($m.Matches[0].Groups[1].Value); use ObjectLookup.h" }
if (-not $slow.Count) { Write-Ok 'game code looks objects up through ObjectLookup.h' }

# Arrows, em dashes, box drawing and emoji. Docs are exempt (CONVENTIONS section 3).
$ranges = @(0x2190, 0x21FF), @(0x27F0, 0x27FF), @(0x2900, 0x297F), @(0x2B00, 0x2BFF), @(0x2014, 0x2015), @(0x2500, 0x259F), @(0x2600, 0x27BF), @(0xFE0F, 0xFE0F)
$banned = '[' + (($ranges | ForEach-Object { '{0}-{1}' -f [char]$_[0], [char]$_[1] }) -join '') + ']|[' + [char]0xD83C + '-' + [char]0xD83E + ']'
$textExt = '\.(cpp|h|hpp|c|lua|ps1|psm1|txt|ini|cmake|py|json|bat|md|clang-format|gitattributes|gitignore|yml)$'
$tracked = @(Invoke-Git @('ls-files') | Where-Object { $_ -match $textExt -and $_ -notlike 'external/*' -and (Test-Path (Join-Path $Root $_) -PathType Leaf) })
$bad = 0; $utf8 = New-Object Text.UTF8Encoding $false
foreach ($rel in $tracked) {
    $bytes = [IO.File]::ReadAllBytes((Join-Path $Root $rel))
    if ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) { Write-Fail "$rel starts with a UTF-8 BOM"; $bad++ }
    if ($rel -notmatch '^(mod|scripts|tools)/' -or $rel -like '*.md') { continue }
    $n = 0
    foreach ($line in $utf8.GetString($bytes) -split '\n') {
        $n++
        if ($line -match $banned) { Write-Fail ("{0}:{1} has U+{2:X4}" -f $rel, $n, [int][char]$Matches[0][0]); $bad++ }
    }
}
if (-not $bad) { Write-Ok "no BOMs, and no arrows, em dashes, box drawing or emoji in mod/, scripts/ or tools/ ($($tracked.Count) files)" }

$bad = 0
foreach ($line in Invoke-Git @('ls-files', '--eol')) {
    if ($line -notmatch '^i/(\S*)\s+w/(\S*)\s+attr/(.*?)\s*\t(.+)$') { continue }
    $index, $work, $attr, $rel = $Matches[1..4]
    if ($index -eq 'crlf' -or $index -eq 'mixed') { Write-Fail "$rel is committed with $index line endings"; $bad++ }
    elseif ($work -eq 'mixed') { Write-Warn "$rel has mixed line endings here (git add normalizes them)"; $bad++ }
    elseif ($attr -match 'eol=crlf' -and $work -eq 'lf') { Write-Warn "$rel has LF here but checks out as CRLF (git checkout -- it to refresh)"; $bad++ }
}
if (-not $bad) { Write-Ok 'line endings match .gitattributes' }

# Commit messages: banned characters or tool trailers. Commits already pushed can't be fixed, so they only warn.
$pushed = New-Object 'System.Collections.Generic.HashSet[string]'
$hasRemote = (Invoke-Git @('rev-parse', '--verify', '-q', 'origin/main')) -match '^[0-9a-f]{40}$'
if ($hasRemote) { foreach ($h in Invoke-Git @('rev-list', 'origin/main')) { [void]$pushed.Add($h) } }
$log = (Invoke-Git @('log', '--format=%H%x1f%s%x1f%b%x1e')) -join "`n"
$bad = 0; $count = 0
foreach ($entry in $log -split '\x1e') {
    $parts = $entry.Trim() -split '\x1f'
    if ($parts.Count -lt 2) { continue }
    $count++
    $why = if ($parts[1] -match $banned) { 'subject has U+{0:X4}' -f [int][char]$Matches[0][0] }
           elseif ("$($parts[2])" -match $banned) { 'body has U+{0:X4}' -f [int][char]$Matches[0][0] }
           elseif ("$($parts[2])" -match '(?im)^(Co-Authored-By:|.*Generated with)') { 'has a tool trailer' }
    if (-not $why) { continue }
    $bad++
    $text = "commit $($parts[0].Substring(0, 7)) $why ($($parts[1]))"
    if ($pushed.Contains($parts[0]) -and -not $Strict) { Write-Warn "$text, already pushed" } else { Write-Fail $text }
}
if (-not $bad) { Write-Ok "commit messages are plain ($count commits)" }

# README "What syncs" settings must be read by Config.cpp and written to its default INI.
$config = Read-Text 'mod/GSSCoop/src/platform/Config.cpp'
$section = Find-Value $readme '(?s)## What syncs(.*?)\r?\n## ' 'the README What syncs section'
$flags = @()
foreach ($line in "$section" -split '\r?\n') {
    if ($line -match '^\|(?!---)(?!\s*What\s*\|).*\|([^|]*)\|\s*$') { $flags += [regex]::Matches($Matches[1], '`(\w+)`') | ForEach-Object { $_.Groups[1].Value } }
}
$bad = 0
foreach ($flag in $flags | Sort-Object -Unique) {
    if ($config -notmatch "switch_on\(path, L`"\w+`", L`"$flag`"") { Write-Fail "README setting $flag isn't read in Config.cpp"; $bad++ }
    elseif ($config -notmatch "(?m)^$flag=") { Write-Fail "README setting $flag isn't in Config.cpp's default INI"; $bad++ }
}
if (-not $flags) { Write-Fail "no settings found in the README What syncs table" }
elseif (-not $bad) { Write-Ok "README settings all exist in Config.cpp ($(@($flags | Sort-Object -Unique).Count) settings)" }

# clang-format from the Visual Studio install, which is what the IDE formats with.
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$clang = if (-not $NoFormat -and (Test-Path $vswhere)) {
    & $vswhere -all -prerelease -products * -property installationPath |
        ForEach-Object { Join-Path $_ 'VC\Tools\Llvm\x64\bin\clang-format.exe' } | Where-Object { Test-Path $_ } | Select-Object -First 1
}
if (-not $NoFormat -and -not $clang) { Write-Warn 'clang-format not found under Visual Studio (C++ Clang tools); skipped' }
elseif ($clang) {
    $sources = @(Invoke-Git @('ls-files', 'mod/*.cpp', 'mod/*.h', 'mod/*.hpp'))
    $places = @{}
    for ($i = 0; $i -lt $sources.Count; $i += 50) {
        $batch = @($sources[$i..([Math]::Min($i + 49, $sources.Count - 1))] | ForEach-Object { Join-Path $Root $_ })
        foreach ($line in Invoke-Tool $clang (@('--dry-run', '-Werror') + $batch)) {
            if ($line -match '^(.+?):\d+:\d+: (error|warning):') { $rel = Get-Rel $Matches[1]; $places[$rel] = 1 + $places[$rel] }
        }
    }
    $total = ($places.Values | Measure-Object -Sum).Sum
    if (-not $places.Count) { Write-Ok "clang-format clean ($($sources.Count) files)" }
    else { foreach ($k in $places.Keys | Sort-Object) { Write-Fail "clang-format: $k ($($places[$k]) places)" } }
}

Write-Host ("{0} warn, {1} fail" -f $script:warns, $script:fails)
if ($script:fails -gt 0) { exit 1 }
exit 0
