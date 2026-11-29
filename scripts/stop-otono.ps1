$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$pidFile = Join-Path $root 'logs/server.pid'
if (!(Test-Path -LiteralPath $pidFile)) {
    Write-Host 'No bundled server PID file was found.'
    exit 0
}
$serverPid = [int](Get-Content -LiteralPath $pidFile -Raw).Trim()
$process = Get-Process -Id $serverPid -ErrorAction SilentlyContinue
if ($process) {
    Stop-Process -Id $serverPid
    $process.WaitForExit(10000)
}
Remove-Item -LiteralPath $pidFile -Force
Write-Host 'Bundled Otono server stopped.' -ForegroundColor Green
