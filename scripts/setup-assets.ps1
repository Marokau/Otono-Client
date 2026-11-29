param(
    [string]$Source = (Join-Path (Split-Path -Parent $PSScriptRoot) 'MapleStory'),
    [string]$Destination = (Join-Path (Split-Path -Parent $PSScriptRoot) 'assets'),
    [switch]$Copy
)

$ErrorActionPreference = 'Stop'
$required = @('Base.wz','Character.wz','Effect.wz','Etc.wz','Item.wz','Map.wz','Mob.wz',
    'Morph.wz','Npc.wz','Quest.wz','Reactor.wz','Skill.wz','Sound.wz','String.wz','UI.wz')

if (!(Test-Path -LiteralPath $Source -PathType Container)) {
    throw "Compatible client folder not found: $Source`nPlace the client files in MapleStory, then run Setup-Assets.cmd again."
}

$resolvedSource = (Resolve-Path -LiteralPath $Source).Path
New-Item -ItemType Directory -Force -Path $Destination | Out-Null
$resolvedDestination = (Resolve-Path -LiteralPath $Destination).Path
$missing = [Collections.Generic.List[string]]::new()
$selected = @{}

foreach ($name in $required) {
    $direct = Join-Path $resolvedSource $name
    if (Test-Path -LiteralPath $direct -PathType Leaf) {
        $selected[$name] = (Resolve-Path -LiteralPath $direct).Path
        continue
    }
    $matches = @(Get-ChildItem -LiteralPath $resolvedSource -Filter $name -File -Recurse -ErrorAction SilentlyContinue)
    if ($matches.Count -eq 0) { $missing.Add($name); continue }
    $selected[$name] = $matches[0].FullName
}

if ($missing.Count -gt 0) {
    throw "The compatible client folder is incomplete. Missing: $($missing -join ', ')"
}

foreach ($name in $required) {
    $sourceFile = $selected[$name]
    $destinationFile = Join-Path $resolvedDestination $name
    if (Test-Path -LiteralPath $destinationFile) {
        $existing = Get-Item -LiteralPath $destinationFile
        $incoming = Get-Item -LiteralPath $sourceFile
        if ($existing.Length -eq $incoming.Length) { continue }
        throw "Existing asset differs from the selected source: $destinationFile`nRemove it explicitly before replacing it."
    }
    if ($Copy) {
        Copy-Item -LiteralPath $sourceFile -Destination $destinationFile
        continue
    }
    try {
        New-Item -ItemType HardLink -Path $destinationFile -Target $sourceFile -ErrorAction Stop | Out-Null
    } catch {
        Copy-Item -LiteralPath $sourceFile -Destination $destinationFile
    }
}

Write-Host "Asset setup complete: $resolvedDestination" -ForegroundColor Green
Write-Host 'The source files remain in MapleStory. Otono is ready to start.'
