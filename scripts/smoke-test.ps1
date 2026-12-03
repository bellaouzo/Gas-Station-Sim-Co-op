<#
.SYNOPSIS
  Two-instance smoke test: start a host and a client, let them connect by themselves, check both logs.
.DESCRIPTION
  Runs launch-two.ps1 -Auto: the host loads its latest save and hosts, then the client joins
  127.0.0.1 from the main menu (with LoadHostStation on it loads the host's world first). Passes when
  the client's log says it joined and the host's log says the client's player arrived.
  Needs: the mod deployed, Steam running, a save to continue, Method Auto or Direct (the client joins
  over ENet) and SyncPlayers on. Both instances share one save folder, as in any two-instance test.
  Closes both games at the end unless -KeepOpen. Exit code 0 on pass, 1 on fail.
.EXAMPLE
  .\scripts\smoke-test.ps1
  .\scripts\smoke-test.ps1 -KeepOpen -JoinWaitSeconds 300
#>
param(
    [string] $GameDir = 'D:\SteamLibrary\steamapps\common\Gas Station Simulator',
    [int] $HostWaitSeconds = 180,
    [int] $JoinWaitSeconds = 240,
    [switch] $KeepOpen
)
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'lib\CoopLogs.ps1')
$win64 = Join-Path $GameDir 'GSS2\Binaries\Win64'
$logDir = Get-CoopLogDir $win64
$fail = ' error \[(session|world|net)\]'

function Close-Games {
    $running = @(Get-Process -Name 'GSS2*' -ErrorAction SilentlyContinue)
    if (-not $running) { return }
    Write-Host 'Closing both games...'
    foreach ($p in $running) { [void]$p.CloseMainWindow() }
    $deadline = (Get-Date).AddSeconds(20)
    while ((Get-Date) -lt $deadline -and @($running | Where-Object { -not $_.HasExited }).Count) { Start-Sleep -Seconds 1 }
    $running | Where-Object { -not $_.HasExited } | Stop-Process -Force -ErrorAction SilentlyContinue
}

function Show-Log([string] $Role, [string] $Path) {
    if (-not $Path) { Write-Host "  ${Role}: no log found"; return }
    $lines = @(Read-CoopLog $Path)
    $errors = @($lines | Where-Object { $_ -match ' error \[' })
    $warnings = @($lines | Where-Object { $_ -match ' warning \[' })
    Write-Host "  ${Role}: $Path ($($errors.Count) errors, $($warnings.Count) warnings)"
    $errors | Select-Object -First 10 | ForEach-Object { Write-Host "    $_" -ForegroundColor Red }
}

$since = Get-Date
$result = $null
try {
    & (Join-Path $PSScriptRoot 'launch-two.ps1') -GameDir $GameDir -Auto -HostWaitSeconds $HostWaitSeconds
    $procs = @(Get-Process -Name 'GSS2*' | Sort-Object StartTime)
    Write-Host "Waiting up to $JoinWaitSeconds s for the client to join..."
    $joined = Wait-CoopLogLine -LogDir $logDir -Role 'client' -Since $since -Pattern '\[session\] joined .* as player \d+' `
        -FailPattern $fail -Process $procs[-1] -TimeoutSeconds $JoinWaitSeconds
    $result = if (-not $joined.Ok) { "client did not join: $($joined.Line)" } else {
        $seen = Wait-CoopLogLine -LogDir $logDir -Role 'host' -Since $since -Pattern "\[game\] player \d+ '.*' joined" `
            -FailPattern $fail -Process $procs[0] -TimeoutSeconds 30
        if ($seen.Ok) { '' } else { "host never saw the client's player: $($seen.Line)" }
    }
}
catch {
    $result = $_.Exception.Message
}

Write-Host ''
Write-Host 'Logs:'
Show-Log 'host' (Find-CoopLog $logDir 'host' $since).FullName
Show-Log 'client' (Find-CoopLog $logDir 'client' $since).FullName
if (-not $KeepOpen) { Close-Games }

if ($result) {
    Write-Host "FAIL: $result" -ForegroundColor Red
    exit 1
}
Write-Host 'PASS: the client joined and the host sees its player' -ForegroundColor Green
exit 0
