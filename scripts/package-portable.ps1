param(
    [Parameter(Mandatory=$true)][string]$ClientExe,
    [Parameter(Mandatory=$true)][string]$ServerJar,
    [Parameter(Mandatory=$true)][string]$ServerData,
    [Parameter(Mandatory=$true)][string]$JavaHome,
    [Parameter(Mandatory=$true)][string]$VCRuntimeDirectory,
    [Parameter(Mandatory=$true)][string]$Output
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
foreach ($required in @($ClientExe,$ServerJar,$ServerData,(Join-Path $JavaHome 'bin/java.exe'),
        (Join-Path $VCRuntimeDirectory 'msvcp140.dll'),(Join-Path $VCRuntimeDirectory 'vcruntime140.dll'),
        (Join-Path $VCRuntimeDirectory 'vcruntime140_1.dll'))) {
    if (!(Test-Path -LiteralPath $required)) { throw "Packaging input not found: $required" }
}
$outputParentInput = Split-Path -Parent $Output
if ([string]::IsNullOrWhiteSpace($outputParentInput) -or !(Test-Path -LiteralPath $outputParentInput -PathType Container)) {
    throw 'The portable output must have an existing explicit parent directory.'
}
$allowedParent = (Resolve-Path -LiteralPath $outputParentInput).Path.TrimEnd([IO.Path]::DirectorySeparatorChar)
$expectedOutput = [IO.Path]::GetFullPath($Output).TrimEnd([IO.Path]::DirectorySeparatorChar)
if (!$expectedOutput.StartsWith($allowedParent + [IO.Path]::DirectorySeparatorChar,
        [StringComparison]::OrdinalIgnoreCase) -or $expectedOutput -eq $allowedParent) {
    throw "Unsafe portable output path: $expectedOutput"
}
if (Test-Path -LiteralPath $expectedOutput) {
    $resolvedOutput = (Resolve-Path -LiteralPath $expectedOutput).Path.TrimEnd([IO.Path]::DirectorySeparatorChar)
    if ($resolvedOutput -ne $expectedOutput) { throw "Unexpected resolved output path: $resolvedOutput" }
    Remove-Item -LiteralPath $resolvedOutput -Recurse -Force
}
$Output = $expectedOutput

New-Item -ItemType Directory -Force -Path $Output | Out-Null
foreach ($directory in @('assets','MapleStory','runtime','server','server/data','scripts','logs')) {
    New-Item -ItemType Directory -Force -Path (Join-Path $Output $directory) | Out-Null
}

Copy-Item -LiteralPath $ClientExe -Destination (Join-Path $Output 'Otono.exe')
foreach ($runtime in @('msvcp140.dll','vcruntime140.dll','vcruntime140_1.dll')) {
    Copy-Item -LiteralPath (Join-Path $VCRuntimeDirectory $runtime) -Destination $Output
}
Copy-Item -LiteralPath (Join-Path $root 'config.lua') -Destination $Output
Copy-Item -LiteralPath (Join-Path $root 'packaging/windows/Start-Otono.cmd') -Destination $Output
Copy-Item -LiteralPath (Join-Path $root 'packaging/windows/Stop-Otono.cmd') -Destination $Output
Copy-Item -LiteralPath (Join-Path $root 'packaging/windows/Setup-Assets.cmd') -Destination $Output
Copy-Item -LiteralPath (Join-Path $root 'packaging/windows/MapleStory-README.txt') `
    -Destination (Join-Path $Output 'MapleStory/README.txt')
Copy-Item -LiteralPath (Join-Path $root 'scripts/setup-assets.ps1') -Destination (Join-Path $Output 'scripts')
Copy-Item -LiteralPath (Join-Path $root 'scripts/start-otono.ps1') -Destination (Join-Path $Output 'scripts')
Copy-Item -LiteralPath (Join-Path $root 'scripts/stop-otono.ps1') -Destination (Join-Path $Output 'scripts')
Copy-Item -LiteralPath (Join-Path $root 'packaging/windows/README.txt') -Destination $Output
Copy-Item -LiteralPath $ServerJar -Destination (Join-Path $Output 'server/server.jar')
Copy-Item -LiteralPath (Join-Path $root 'packaging/windows/server-config.yaml') `
    -Destination (Join-Path $Output 'server/config.yaml')
Copy-Item -Path (Join-Path $ServerData '*') -Destination (Join-Path $Output 'server/data') -Recurse
Get-ChildItem -LiteralPath (Join-Path $Output 'server/data') -File -Recurse | Where-Object {
    $_.Name -match '(?i)\.(db|sqlite|sqlite3)(-.+)?$|\.log$'
} | Remove-Item -Force
Copy-Item -LiteralPath $JavaHome -Destination (Join-Path $Output 'runtime/java') -Recurse

Write-Host "Portable package created: $Output" -ForegroundColor Green
Write-Host 'No WZ archives or existing server database were included.'
