<#
.SYNOPSIS
  Scaffold a new synced system (docs/systems/ADDING.md steps 1 and 3).
.DESCRIPTION
  Writes core/sync/<Name>Sync.{h,cpp}, mod/tests/test_<name>.cpp and game/<Folder>/<Name>Share.{h,cpp},
  adds the .cpp files to both CMake lists, then prints the steps left to do by hand.
  -Remove takes all of that out again. -WhatIf shows what would change.
.EXAMPLE
  .\scripts\new-system.ps1 -Name Fuel                   # game/fuel/FuelShare
  .\scripts\new-system.ps1 -Name FuelPrice -Folder shop # game/shop/FuelPriceShare
  .\scripts\new-system.ps1 -Name Fuel -Remove
#>
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory)] [ValidatePattern('^[A-Z][A-Za-z0-9]*$')] [string] $Name,
    [ValidatePattern('^[a-z][a-z0-9_]*(/[a-z][a-z0-9_]*)*$')] [string] $Folder,
    [switch] $Remove
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$src = Join-Path $root 'mod\GSSCoop\src'
$snake = ($Name -creplace '([a-z0-9])([A-Z])', '$1_$2').ToLower()
if (-not $Folder) { $Folder = $snake }

$syncH = "core/sync/${Name}Sync.h"
$shareH = "game/$Folder/${Name}Share.h"
$files = [ordered]@{
    (Join-Path $src $syncH) = @"
#pragma once

namespace gsscoop::core
{

// The pure part of $snake sync (docs/systems/$snake.md): change detection and validation, no UE4SS.
class ${Name}Sync
{
  public:
    void reset();
};

} // namespace gsscoop::core
"@
    (Join-Path $src "core/sync/${Name}Sync.cpp") = @"
#include "${Name}Sync.h"

namespace gsscoop::core
{

void ${Name}Sync::reset()
{
}

} // namespace gsscoop::core
"@
    (Join-Path $root "mod/tests/test_$snake.cpp") = @"
#include "Check.h"

#include "$syncH"

using namespace gsscoop::core;

TEST(${snake}_sync_resets)
{
    ${Name}Sync sync;
    sync.reset();
    CHECK(true);
}
"@
    (Join-Path $src $shareH) = @"
#pragma once
#include "$syncH"
#include "core/session/Session.h"

namespace gsscoop::game
{

// docs/systems/$snake.md
class ${Name}Share
{
  public:
    void start(core::Role role);
    void stop();

    void tick(core::Session& session, double now);
    void on_join(core::Session& session, core::PlayerId id, double now);      // host
    void on_report(core::Session& session, core::PlayerId from, double now);  // host
    void on_state(core::Session& session, double now);                        // client

  private:
    core::${Name}Sync m_sync;
    core::Role m_role{core::Role::Host};
    bool m_running{};
};

} // namespace gsscoop::game
"@
    (Join-Path $src "game/$Folder/${Name}Share.cpp") = @"
#include "${Name}Share.h"

namespace gsscoop::game
{

void ${Name}Share::start(core::Role role)
{
    m_role = role;
    m_running = true;
    m_sync.reset();
}

void ${Name}Share::stop()
{
    m_running = false;
    m_sync.reset();
}

void ${Name}Share::tick(core::Session& /*session*/, double /*now*/)
{
    if (!m_running)
    {
        return;
    }
}

void ${Name}Share::on_join(core::Session& /*session*/, core::PlayerId /*id*/, double /*now*/)
{
    if (!m_running)
    {
        return;
    }
}

void ${Name}Share::on_report(core::Session& /*session*/, core::PlayerId /*from*/, double /*now*/)
{
    if (!m_running)
    {
        return;
    }
}

void ${Name}Share::on_state(core::Session& /*session*/, double /*now*/)
{
    if (!m_running)
    {
        return;
    }
}

} // namespace gsscoop::game
"@
}

# Each entry: the CMake file, the line, and the folder prefix its group shares (empty = the test list).
$cmake = @(
    @{ File = 'mod\GSSCoop\CMakeLists.txt'; Line = "    src/core/sync/${Name}Sync.cpp"; Group = 'src/core/sync/' }
    @{ File = 'mod\GSSCoop\CMakeLists.txt'; Line = "    src/game/$Folder/${Name}Share.cpp"; Group = "src/game/$Folder/" }
    @{ File = 'mod\tests\CMakeLists.txt'; Line = "    test_$snake.cpp"; Group = '' }
    @{ File = 'mod\tests\CMakeLists.txt'; Line = "    `"`${COOP_SRC}/core/sync/${Name}Sync.cpp`""; Group = '${COOP_SRC}/core/sync/' }
)

function Read-Lines([string] $path) {
    $text = [IO.File]::ReadAllText($path)
    $script:eol = if ($text.Contains("`r`n")) { "`r`n" } else { "`n" }
    $script:bom = [IO.File]::ReadAllBytes($path)[0] -eq 0xEF
    , [Collections.Generic.List[string]] ($text.TrimEnd("`r", "`n") -split "`r?`n")
}

function Write-Lines([string] $path, $lines) {
    $enc = New-Object Text.UTF8Encoding($script:bom)
    [IO.File]::WriteAllText($path, ($lines -join $script:eol) + $script:eol, $enc)
}

# Sorted into its folder's group; a new game folder gets a group of its own, in folder order.
function Add-CMakeLine($lines, $entry) {
    $item = $entry.Line.Trim()
    $isTest = -not $entry.Group
    $pattern = if ($isTest) { '^\s+test_\w+\.cpp$' } else { '^\s+"?' + [regex]::Escape($entry.Group) + '[^/]+\.cpp"?$' }
    $matched = @(for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match $pattern) { $i } })
    if ($matched.Count -gt 0) {
        $after = @($matched | Where-Object { [string]::CompareOrdinal($lines[$_].Trim(), $item) -gt 0 })
        if ($isTest -or $after.Count -eq 0) { $lines.Insert($matched[-1] + 1, $entry.Line) }
        else { $lines.Insert($after[0], $entry.Line) }
        return
    }
    $last = -1
    for ($i = 1; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -notmatch '^\s+(src/game/.*/)[^/]+\.cpp$') { continue }
        if ($lines[$i - 1] -eq '' -and [string]::CompareOrdinal($Matches[1], $entry.Group) -gt 0) {
            $lines.InsertRange($i, [string[]] @($entry.Line, ''))
            return
        }
        $last = $i
    }
    $lines.InsertRange($last + 1, [string[]] @('', $entry.Line))
}

function Remove-CMakeLine($lines, $entry) {
    $i = $lines.IndexOf($entry.Line)
    if ($i -lt 0) { return }
    $lines.RemoveAt($i)
    $alone = $i -gt 0 -and $lines[$i - 1] -eq '' -and ($i -eq $lines.Count -or $lines[$i] -notmatch '\.cpp"?$')
    if ($alone) { $lines.RemoveAt($i - 1) }
}

foreach ($file in ($cmake.File | Select-Object -Unique)) {
    $path = Join-Path $root $file
    $lines = Read-Lines $path
    foreach ($entry in ($cmake | Where-Object { $_.File -eq $file })) {
        $present = $lines.Contains($entry.Line)
        if ($Remove -and $present) { Remove-CMakeLine $lines $entry }
        elseif (-not $Remove -and -not $present) { Add-CMakeLine $lines $entry }
    }
    if ($PSCmdlet.ShouldProcess($file, $(if ($Remove) { 'remove lines' } else { 'add lines' }))) { Write-Lines $path $lines }
}

foreach ($path in $files.Keys) {
    $rel = $path.Substring($root.Length + 1)
    if ($Remove) {
        if ((Test-Path $path) -and $PSCmdlet.ShouldProcess($rel, 'delete')) { Remove-Item $path }
        continue
    }
    if (Test-Path $path) { Write-Warning "$rel already exists, left as it is"; continue }
    if ($PSCmdlet.ShouldProcess($rel, 'create')) {
        New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null
        [IO.File]::WriteAllText($path, $files[$path].Replace("`r`n", "`n") + "`n")
    }
}
$gameDir = Join-Path $src "game/$Folder"
if ($Remove -and (Test-Path $gameDir) -and -not (Get-ChildItem $gameDir) -and $PSCmdlet.ShouldProcess($gameDir, 'delete empty folder')) {
    Remove-Item $gameDir
}
if ($Remove) { return }

$p = 'mod/GSSCoop/src'
Write-Host @"

Scaffolded $Name. Still to do by hand (docs/systems/ADDING.md):
  1. Message ids: $p/core/protocol/MsgType.h (a free block of ten).
  2. Message structs with k_type, k_fields and valid(): $p/core/protocol/Protocol.h or a new ${Name}Messages.h,
     each added to the Message variant in Protocol.h.
  3. Events: namespace ev and SessionEvent in $p/core/session/Session.h, mapped in $p/core/session/StateEvents.cpp.
  4. Bump k_protocol_version in $p/core/Version.h.
  5. Wiring: $p/game/SyncSystems.h and $p/game/SyncSystems.cpp (member, on() overloads, start/stop/tick, on_join).
  6. Setting: Share$Name under [Sharing] in $p/platform/Config.h and $p/platform/Config.cpp.
  7. Docs: docs/protocol.md, README.md (What syncs), CHANGELOG.md, docs/ARCHITECTURE.md, docs/systems/$snake.md.
Then run .\scripts\build.ps1 -Tests and .\scripts\check-size.ps1.
"@
