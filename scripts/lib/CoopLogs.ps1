# Reading one game instance's GSSCoop log for the launch scripts. Dot-source it.
# Each instance writes ue4ss\Mods\GSSCoop\logs\gsscoop-<role>-<start time>.log.

function Get-CoopLogDir([string] $Win64) {
    Join-Path $Win64 'ue4ss\Mods\GSSCoop\logs'
}

# The newest log of that role written since $Since, or $null.
function Find-CoopLog([string] $LogDir, [string] $Role, [datetime] $Since) {
    if (-not (Test-Path $LogDir)) { return $null }
    Get-ChildItem -LiteralPath $LogDir -Filter "gsscoop-$Role-*.log" -File |
        Where-Object { $_.LastWriteTime -ge $Since } |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
}

# The game keeps its log open for writing, so it is read with sharing.
function Read-CoopLog([string] $Path) {
    $stream = [System.IO.File]::Open($Path, 'Open', 'Read', 'ReadWrite')
    try {
        $reader = New-Object System.IO.StreamReader($stream)
        $reader.ReadToEnd() -split "`r?`n"
    }
    finally { $stream.Dispose() }
}

# Waits until the role's log has a line matching $Pattern. Gives up when a line matching $FailPattern
# comes first, when $Process exits, or after $TimeoutSeconds.
# Returns Ok, Line (the matching line or why it gave up) and Path.
function Wait-CoopLogLine {
    param(
        [string] $LogDir,
        [string] $Role,
        [datetime] $Since,
        [string] $Pattern,
        [string] $FailPattern,
        [System.Diagnostics.Process] $Process,
        [int] $TimeoutSeconds = 180
    )
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    $path = $null
    while ((Get-Date) -lt $deadline) {
        if (-not $path) { $path = (Find-CoopLog $LogDir $Role $Since).FullName }
        if ($path) {
            foreach ($line in Read-CoopLog $path) {
                if ($line -match $Pattern) { return [pscustomobject]@{ Ok = $true; Line = $line; Path = $path } }
                if ($FailPattern -and $line -match $FailPattern) {
                    return [pscustomobject]@{ Ok = $false; Line = $line; Path = $path }
                }
            }
        }
        if ($Process -and $Process.HasExited) {
            return [pscustomobject]@{ Ok = $false; Line = "the $Role game closed (exit code $($Process.ExitCode))"; Path = $path }
        }
        Start-Sleep -Seconds 2
    }
    $why = if ($path) { "no match in $TimeoutSeconds s" } else { "no $Role log appeared in $TimeoutSeconds s" }
    [pscustomobject]@{ Ok = $false; Line = $why; Path = $path }
}
