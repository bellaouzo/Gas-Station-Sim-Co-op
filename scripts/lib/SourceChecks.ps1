# check-repo.ps1's source tree checks. Dot-source it after Write-Ok, Write-Fail and Get-Rel exist.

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

# Every .cpp in its CMake list, the include rules, file names that repeat and slow object lookups.
function Test-SourceLayout([string] $Root) {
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
}
