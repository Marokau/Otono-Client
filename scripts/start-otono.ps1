param([int]$StartupTimeoutSeconds = 90)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$assets = Join-Path $root 'assets'
$java = Join-Path $root 'runtime/java/bin/java.exe'
$serverJar = Join-Path $root 'server/server.jar'
$serverData = Join-Path $root 'server/data'
$client = Join-Path $root 'Otono.exe'
$logs = Join-Path $root 'logs'
$pidFile = Join-Path $logs 'server.pid'

foreach ($required in @($java,$serverJar,$serverData,$client)) {
    if (!(Test-Path -LiteralPath $required)) { throw "Portable package is incomplete: $required" }
}

$requiredArchives = @('Base.wz','Character.wz','Effect.wz','Etc.wz','Item.wz','Map.wz','Mob.wz',
    'Morph.wz','Npc.wz','Quest.wz','Reactor.wz','Skill.wz','Sound.wz','String.wz','UI.wz')
if ($requiredArchives.Where({!(Test-Path -LiteralPath (Join-Path $assets $_))}).Count -gt 0) {
    & (Join-Path $PSScriptRoot 'setup-assets.ps1')
}

New-Item -ItemType Directory -Force -Path $logs | Out-Null
$alreadyListening = $false
try { $alreadyListening = (Test-NetConnection -ComputerName 127.0.0.1 -Port 8484 -WarningAction SilentlyContinue).TcpTestSucceeded } catch {}
$ownedServerRunning = $false
if (Test-Path -LiteralPath $pidFile) {
    $savedPid = 0
    if ([int]::TryParse((Get-Content -LiteralPath $pidFile -Raw).Trim(), [ref]$savedPid)) {
        $ownedServerRunning = $null -ne (Get-Process -Id $savedPid -ErrorAction SilentlyContinue)
    }
}
if ($alreadyListening -and !$ownedServerRunning) {
    throw 'Port 8484 is already used by another server. Stop that server, then run Start-Otono.cmd again.'
}

if (!$alreadyListening) {
    $env:WZ_DIRECTORY = $assets
    $env:DATA_DIRECTORY = $serverData
    $env:DATABASE_PROVIDER = 'sqlite'
    $env:OTONO_CONFIG = Join-Path $root 'server/config.yaml'
    $env:SERVER_HOST = '127.0.0.1'
    $env:CENTRAL_HOST = '127.0.0.1'
    $quotedServerJar = '"' + $serverJar + '"'
    $server = Start-Process -FilePath $java -ArgumentList @('-Xmx2g','-jar',$quotedServerJar) `
        -WorkingDirectory (Join-Path $root 'server') -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput (Join-Path $logs 'server.out.log') `
        -RedirectStandardError (Join-Path $logs 'server.err.log')
    Set-Content -LiteralPath $pidFile -Value $server.Id -Encoding Ascii

    $deadline = [DateTime]::UtcNow.AddSeconds($StartupTimeoutSeconds)
    do {
        if ($server.HasExited) { throw "The bundled server exited during startup. Read logs/server.err.log and logs/server.out.log." }
        Start-Sleep -Milliseconds 500
        try { $ready = (Test-NetConnection -ComputerName 127.0.0.1 -Port 8484 -WarningAction SilentlyContinue).TcpTestSucceeded } catch { $ready = $false }
    } until ($ready -or [DateTime]::UtcNow -ge $deadline)
    if (!$ready) { throw "The server did not open port 8484 within $StartupTimeoutSeconds seconds. Read the files in logs/." }
}

Start-Process -FilePath $client -WorkingDirectory $root
Write-Host 'Otono started. Use Stop-Otono.cmd to stop the bundled server.' -ForegroundColor Green
