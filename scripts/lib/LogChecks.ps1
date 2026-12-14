# What a GSSCoop log says about the game build: layout mismatches, hooks that never resolved, the car wash
# hook and Steam. Dot-source it. Works on any saved log, so it runs without the game.

# One result per problem, with Level FAIL or WARN and the Text to show.
function Test-CoopLogLines([string[]] $Lines) {
    $out = New-Object System.Collections.Generic.List[object]
    function Add-Result([string] $level, [string] $text) { $out.Add([pscustomobject]@{ Level = $level; Text = $text }) }

    $loadedAt = -1
    $pending = [ordered]@{}
    $steamReady = $false
    $steamWait = $null
    for ($i = 0; $i -lt $Lines.Count; $i++) {
        $line = $Lines[$i]
        if ($loadedAt -lt 0 -and $line -match '\[game\] the save finished loading') { $loadedAt = $i }
        if ($line -match " error \[\w+\] .* the game's layout changed: " -or $line -match ' warning \[layout\] ') {
            Add-Result 'FAIL' "layout: $line"
        }
        elseif ($line -match " warning \[hooks\] [\w-]+: '([^']+)' not found yet") { $pending[$Matches[1]] = $i }
        elseif ($line -match " \[hooks\] [\w-]+: hooked '([^']+)'") { $pending.Remove($Matches[1]) }
        elseif ($line -match ' error \[hooks\] ') { Add-Result 'FAIL' "hooks: $line" }
        elseif ($line -match ' hook pending \[[\w-]+\] (/Script/\S+)') {
            if ($loadedAt -ge 0) { Add-Result 'FAIL' "hooks: $line" }
        }
        elseif ($line -match ' (warning|error) \[carwash\] ') { Add-Result 'FAIL' "carwash: $line" }
        elseif ($line -match ' warning \[steam\] Steam not ready yet') { $steamWait = $line }
        elseif ($line -match ' (warning|error) \[steam\] ') { Add-Result 'FAIL' "steam: $line" }
        if ($line -match ' \[steam\] Steam ready as ') { $steamReady = $true }
    }
    if ($steamWait -and -not $steamReady) { Add-Result 'FAIL' "steam: $steamWait" }

    # Native classes are always loaded, so a /Script/ hook that never resolved is gone from this build.
    # Blueprint classes load when the game needs them (Dennis, the loan biker), so those are only listed.
    foreach ($path in $pending.Keys) {
        if ($path.StartsWith('/Script/')) { Add-Result 'FAIL' "hooks: never resolved: $path" }
        elseif ($loadedAt -ge 0) { Add-Result 'WARN' "hooks: Blueprint hook still pending after the save loaded: $path" }
    }
    if ($loadedAt -lt 0) { Add-Result 'WARN' 'no save finished loading in this log, so pending Blueprint hooks were not checked' }
    , $out
}

# Prints the results of one log and returns the number of FAILs.
function Show-CoopLogChecks([string] $Name, [string[]] $Lines, [switch] $Quiet) {
    $results = Test-CoopLogLines $Lines
    $fails = @($results | Where-Object Level -eq 'FAIL').Count
    $warns = $results.Count - $fails
    foreach ($r in $results) {
        if ($Quiet -and $r.Level -ne 'FAIL') { continue }
        $color = if ($r.Level -eq 'FAIL') { 'Red' } else { 'Yellow' }
        Write-Host ("  {0}  {1}" -f $r.Level, $r.Text) -ForegroundColor $color
    }
    Write-Host ("  {0}: {1} fail, {2} warn" -f $Name, $fails, $warns)
    $fails
}
