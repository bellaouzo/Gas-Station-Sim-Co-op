# Finding the UE4SS dumps under research\dumps (see dump-game.ps1). A build has a plain dump folder
# (build-<id>) and often a -full one, which loaded every asset and so knows more Blueprints.

# Each build's dump folders, the highest build ID first, and within a build the -full folder first.
function Get-DumpBuilds([string] $Root) {
    $dirs = Get-ChildItem (Join-Path $Root 'research\dumps') -Directory -ErrorAction SilentlyContinue
    $builds = foreach ($g in $dirs | Group-Object { $_.Name -replace '-full$' }) {
        $id = 0L; [void][long]::TryParse(($g.Name -replace '^build-'), [ref]$id)
        $ordered = @($g.Group | Sort-Object @{ e = { $_.Name -like '*-full' } }, LastWriteTime -Descending)
        [pscustomobject]@{ Id = $id; Name = $g.Name; Dirs = @($ordered | ForEach-Object FullName) }
    }
    $builds | Sort-Object Id -Descending
}

# The given file or folder (UE4SS_ObjectDump.txt, CXXHeaderDump) in every dump of the newest build that has it.
function Get-NewestDumpFiles([string] $Root, [string] $Name) {
    foreach ($build in Get-DumpBuilds $Root) {
        $found = @($build.Dirs | ForEach-Object { Join-Path $_ $Name } | Where-Object { Test-Path $_ })
        if ($found) { return $found }
    }
    @()
}
