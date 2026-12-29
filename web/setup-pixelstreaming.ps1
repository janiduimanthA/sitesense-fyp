# One-time setup for browser play (the website's Play page).
# Downloads Epic's Pixel Streaming server (signalling server + web player) into web\pixelstreaming
# and builds it with the Node.js already on this PC. Run from anywhere:
#   powershell -ExecutionPolicy Bypass -File web\setup-pixelstreaming.ps1
$ErrorActionPreference = 'Stop'

# The UE 5.8 plugin uses the UE5.7 release line of the server (that is what the engine's get_ps_servers.bat picks).
$Release = 'UE5.7-0.1.2'
$Url = "https://github.com/EpicGamesExt/PixelStreamingInfrastructure/releases/download/$Release/$Release.zip"

$Dir = Join-Path $PSScriptRoot 'pixelstreaming'
$Wilbur = Join-Path $Dir 'SignallingWebServer'

if ((Test-Path (Join-Path $Wilbur 'dist\index.js')) -and (Test-Path (Join-Path $Wilbur 'www\player.html'))) {
    Write-Host "Already set up in $Dir (delete the folder to set it up again)."
    exit 0
}

# Antivirus HTTPS scanning (e.g. Avast) breaks npm's certificate check; this makes Node trust Windows' certificates.
$env:NODE_OPTIONS = '--use-system-ca'

if (Test-Path $Dir) { Remove-Item -Recurse -Force $Dir }
New-Item -ItemType Directory -Force $Dir | Out-Null
$Zip = Join-Path $env:TEMP "ps-infra-$Release.zip"
Write-Host "Downloading $Release ..."
Invoke-WebRequest -Uri $Url -OutFile $Zip -UseBasicParsing
Expand-Archive -Path $Zip -DestinationPath $Dir -Force
Remove-Item $Zip
$Inner = Get-ChildItem $Dir -Directory | Where-Object Name -like 'PixelStreamingInfrastructure-*' | Select-Object -First 1
Get-ChildItem $Inner.FullName -Force | Move-Item -Destination $Dir
Remove-Item $Inner.FullName
Set-Content (Join-Path $Dir 'DOWNLOAD_VERSION') $Release

function Invoke-Npm([string]$Where, [string[]]$NpmArgs) {
    Push-Location (Join-Path $Dir $Where)
    try {
        & npm @NpmArgs
        if ($LASTEXITCODE -ne 0) { throw "npm $($NpmArgs -join ' ') failed in $Where" }
    } finally { Pop-Location }
}

Write-Host 'Installing packages (about a minute) ...'
Invoke-Npm '.' @('install', '--no-fund', '--no-audit')

Write-Host 'Building the web player ...'
Invoke-Npm 'Common' @('run', 'build:esm')
Invoke-Npm 'Common' @('run', 'build:cjs')
Invoke-Npm 'Frontend\library' @('run', 'build:esm')
Invoke-Npm 'Frontend\ui-library' @('run', 'build:esm')
$env:WEBPACK_OUTPUT_PATH = Join-Path $Wilbur 'www'
Invoke-Npm 'Frontend\implementations\typescript' @('run', 'build:dev')

Write-Host 'Building the signalling server ...'
Invoke-Npm 'Signalling' @('run', 'build:esm')
Invoke-Npm 'Signalling' @('run', 'build:cjs')
Invoke-Npm 'SignallingWebServer' @('run', 'build')

Write-Host "Done. The backend starts this server itself when someone presses Start on the Play page."
