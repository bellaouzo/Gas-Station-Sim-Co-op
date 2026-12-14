# check-repo.ps1's game build checks. Dot-source it after Write-Ok, Write-Warn and Write-Fail exist.

# The README's compatibility table against k_tested_game_build, and against the build Steam installed.
function Test-GameBuildRefs([string] $Root, [string] $Readme, [string] $GameDir) {
    $row = [regex]::Match($Readme, '(?m)^\| GSSCoop \|.*\r?\n\|[-| ]+\r?\n\| *[^|]+? *\| *([^|]+?) *\|')
    if (-not $row.Success) { Write-Fail "can't find the README compatibility table's first row"; return }
    $cell = $row.Groups[1].Value
    $listed = @([regex]::Matches($cell, '\d+') | ForEach-Object Value)

    $header = [IO.File]::ReadAllText((Join-Path $Root 'mod/GSSCoop/src/core/GameBuild.h'))
    $tested = [regex]::Match($header, 'k_tested_game_build\s*=\s*(\d+)')
    if (-not $tested.Success) { Write-Fail "can't find k_tested_game_build in GameBuild.h" }
    elseif ($listed -notcontains $tested.Groups[1].Value) {
        Write-Fail "k_tested_game_build is $($tested.Groups[1].Value) but the README compatibility table's first row says $cell"
    }
    else { Write-Ok "game build $($tested.Groups[1].Value) in GameBuild.h and the README compatibility table" }

    $manifest = Join-Path $GameDir '..\..\appmanifest_1149620.acf'
    if (-not (Test-Path $manifest)) { Write-Host "SKIP  no $manifest, so the installed game build wasn't compared" -ForegroundColor DarkGray; return }
    $installed = [regex]::Match([IO.File]::ReadAllText($manifest), '"buildid"\s+"(\d+)"')
    if (-not $installed.Success) { Write-Warn "can't read the buildid in $manifest"; return }
    $id = $installed.Groups[1].Value
    if ($listed -notcontains $id) {
        Write-Warn "Steam installed game build $id, but the README compatibility table's first row says $cell (docs/GAME-UPDATE.md)"
    }
    else { Write-Ok "the installed game build $id is the one in the README compatibility table" }
}
