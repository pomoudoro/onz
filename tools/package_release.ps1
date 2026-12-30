#requires -Version 5.1
<#
.SYNOPSIS
  Monta o pacote de release do ONZ (core + panel + hub + config + offsets)
  e compila o instalador Inno Setup em dist\ONZ-Setup-<ver>.exe.

.PARAMETER Version
  Versao do pacote (default: version de hub\src-tauri\tauri.conf.json).

.PARAMETER SkipBuild
  Pula o build C++ (cmake --build --preset x64-release).

.PARAMETER SkipHub
  Pula o build do hub (npm run build -> tauri build --no-bundle).

.PARAMETER SkipInstaller
  So monta dist\stage, sem chamar o ISCC.

.PARAMETER SignUpdate
  Assina o instalador com a chave minisign do updater Tauri e gera dist\latest.json.
  Requer TAURI_SIGNING_PRIVATE_KEY_PATH (ou -SigningKeyPath) e
  TAURI_SIGNING_PRIVATE_KEY_PASSWORD (ou -SigningKeyPassword).

.EXAMPLE
  .\tools\package_release.ps1

.EXAMPLE
  $env:TAURI_SIGNING_PRIVATE_KEY_PATH = "$env:LOCALAPPDATA\onz\keys\hub_updater.key"
  $env:TAURI_SIGNING_PRIVATE_KEY_PASSWORD = "senha"
  .\tools\package_release.ps1 -SignUpdate
#>
[CmdletBinding()]
param(
  [string]$Version = '',
  [switch]$SkipBuild,
  [switch]$SkipHub,
  [switch]$SkipInstaller,
  [switch]$SignUpdate,
  [string]$SigningKeyPath = '',
  [string]$SigningKeyPassword = '',
  [string]$UpdateBaseUrl = '',
  [string]$Iscc = ''
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo

$conf = Get-Content (Join-Path $repo 'hub\src-tauri\tauri.conf.json') -Raw | ConvertFrom-Json
if (-not $Version) { $Version = [string]$conf.version }
if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "Versao invalida: $Version (use x.y.z)" }

$runningHub = Get-Process -Name 'onz-hub' -ErrorAction SilentlyContinue
if ($runningHub) {
  throw "onz-hub.exe em execucao (pid $($runningHub.Id -join ', ')); feche o hub antes de compilar/empacotar."
}

$devshell = Join-Path $PSScriptRoot 'devshell.ps1'

if (-not $SkipBuild) {
  Write-Host "[1/5] build C++ (onz-core, onz-panel)..."
  . $devshell | Out-Host
  $ErrorActionPreference = 'Continue'
  cmake --build --preset x64-release 2>&1 | ForEach-Object { "$_" }
  $code = $LASTEXITCODE
  $ErrorActionPreference = 'Stop'
  if ($code -ne 0) { throw "cmake --build falhou ($code)" }
} else {
  Write-Host "[1/5] build C++ pulado (-SkipBuild)"
}

if (-not $SkipHub) {
  Write-Host "[2/5] build hub (Tauri 2, --no-bundle)..."
  . $devshell | Out-Host
  $env:Path = "$env:USERPROFILE\.cargo\bin;$env:Path"
  Push-Location (Join-Path $repo 'hub')
  try {
    $ErrorActionPreference = 'Continue'
    cmd /c "npm run build 2>&1"
    $code = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    if ($code -ne 0) { throw "npm run build falhou ($code)" }
  } finally {
    Pop-Location
  }
} else {
  Write-Host "[2/5] build do hub pulado (-SkipHub)"
}

$core = Join-Path $repo 'build\x64-release\bin\onz-core.exe'
$panel = Join-Path $repo 'build\x64-release\bin\onz-panel.exe'
$hubExe = Join-Path $repo 'hub\src-tauri\target\release\onz-hub.exe'
$defaultCfg = Join-Path $repo 'config\default.json'
$offsetsBuild = Join-Path $repo 'offsets\builds\27459479'
foreach ($p in @($core, $panel, $hubExe, $defaultCfg, $offsetsBuild)) {
  if (-not (Test-Path $p)) { throw "Artefato ausente: $p (rode sem -Skip* ou compile antes)" }
}

Write-Host "[3/5] staging em dist\stage..."
$dist = Join-Path $repo 'dist'
$stage = Join-Path $dist 'stage'
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force -Path `
  (Join-Path $stage 'bin'), `
  (Join-Path $stage 'config'), `
  (Join-Path $stage 'offsets\builds\27459479') | Out-Null

Copy-Item $hubExe (Join-Path $stage 'onz-hub.exe')
Copy-Item $core (Join-Path $stage 'bin\onz-core.exe')
Copy-Item $panel (Join-Path $stage 'bin\onz-panel.exe')
Copy-Item $defaultCfg (Join-Path $stage 'config\default.json')
$presetsDir = Join-Path $repo 'config\presets'
if (Test-Path $presetsDir) {
  New-Item -ItemType Directory -Force -Path (Join-Path $stage 'config\presets') | Out-Null
  Get-ChildItem $presetsDir -Filter *.json -File | ForEach-Object {
    Copy-Item $_.FullName (Join-Path $stage 'config\presets')
  }
}
Get-ChildItem $offsetsBuild -Filter *.json -File | ForEach-Object {
  Copy-Item $_.FullName (Join-Path $stage 'offsets\builds\27459479')
}
Copy-Item (Join-Path $repo 'LICENSE') (Join-Path $stage 'LICENSE')
Copy-Item (Join-Path $repo 'README.md') (Join-Path $stage 'README.md')
Set-Content -Path (Join-Path $stage 'VERSION') -Value $Version -Encoding ascii

$stageFiles = Get-ChildItem $stage -Recurse -File
Write-Host ("  {0} arquivos, {1:N1} MB" -f $stageFiles.Count, (($stageFiles | Measure-Object Length -Sum).Sum / 1MB))

$installerPath = Join-Path $dist "ONZ-Setup-$Version.exe"

if (-not $SkipInstaller) {
  Write-Host "[4/5] instalador Inno Setup..."
  if (-not $Iscc) {
    $candidates = @(
      (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
      (Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe'),
      (Join-Path $env:ProgramFiles 'Inno Setup 6\ISCC.exe')
    )
    $Iscc = $candidates | Where-Object { Test-Path $_ } | Select-Object -First 1
  }
  if (-not $Iscc) { throw 'ISCC.exe nao encontrado. Instale o Inno Setup 6 (winget install JRSoftware.InnoSetup --scope user) ou passe -Iscc.' }
  if (Test-Path $installerPath) { Remove-Item -Force $installerPath }
  $ErrorActionPreference = 'Continue'
  & $Iscc "/DMyAppVersion=$Version" "/DMyStageDir=$stage" (Join-Path $repo 'installer\onz.iss') 2>&1 | ForEach-Object { "$_" }
  $code = $LASTEXITCODE
  $ErrorActionPreference = 'Stop'
  if ($code -ne 0) { throw "ISCC falhou ($code)" }
  if (-not (Test-Path $installerPath)) { throw "instalador nao gerado: $installerPath" }
  Write-Host ("  {0} ({1:N1} MB)" -f $installerPath, ((Get-Item $installerPath).Length / 1MB))
} else {
  Write-Host "[4/5] instalador pulado (-SkipInstaller)"
}

if ($SignUpdate) {
  Write-Host "[5/5] assinando updater (minisign) e gerando latest.json..."
  if (-not $SigningKeyPath) { $SigningKeyPath = $env:TAURI_SIGNING_PRIVATE_KEY_PATH }
  if (-not $SigningKeyPassword) { $SigningKeyPassword = $env:TAURI_SIGNING_PRIVATE_KEY_PASSWORD }
  if (-not $SigningKeyPath -or -not (Test-Path $SigningKeyPath)) {
    throw 'Chave privada do updater nao encontrada: defina TAURI_SIGNING_PRIVATE_KEY_PATH ou -SigningKeyPath.'
  }
  if (-not $SigningKeyPassword) { throw 'Senha da chave do updater ausente: defina TAURI_SIGNING_PRIVATE_KEY_PASSWORD.' }
  if (-not (Test-Path $installerPath)) { throw "instalador ausente para assinar: $installerPath" }
  $sigFile = "$installerPath.sig"
  if (Test-Path $sigFile) { Remove-Item -Force $sigFile }
  $env:TAURI_SIGNING_PRIVATE_KEY_PATH = $SigningKeyPath
  $env:TAURI_SIGNING_PRIVATE_KEY_PASSWORD = $SigningKeyPassword
  $env:Path = "$env:USERPROFILE\.cargo\bin;$env:Path"
  Push-Location (Join-Path $repo 'hub')
  try {
    $ErrorActionPreference = 'Continue'
    cmd /c "npx tauri signer sign -f `"$SigningKeyPath`" -p `"$SigningKeyPassword`" --app-version `"$Version`" `"$installerPath`" 2>&1"
    $code = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    if ($code -ne 0) { throw "tauri signer sign falhou ($code)" }
  } finally {
    Pop-Location
  }
  if (-not (Test-Path $sigFile)) { throw "assinatura nao gerada: $sigFile" }
  $signature = (Get-Content $sigFile -Raw).Trim()
  if (-not $UpdateBaseUrl) {
    $UpdateBaseUrl = "https://github.com/pomoudoro/onz/releases/download/v$Version"
  }
  $latest = [ordered]@{
    version   = $Version
    notes     = "ONZ $Version - hub Tauri 2, onboarding, updater assinado e instalador Inno Setup."
    pub_date  = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
    platforms = [ordered]@{
      'windows-x86_64' = [ordered]@{
        signature = $signature
        url       = "$($UpdateBaseUrl.TrimEnd('/'))/ONZ-Setup-$Version.exe"
      }
    }
  }
  $latestPath = Join-Path $dist 'latest.json'
  # UTF-8 sem BOM: o updater Tauri/serde_json rejeita BOM no inicio do JSON.
  $latestJson = ($latest | ConvertTo-Json -Depth 5) + "`n"
  [System.IO.File]::WriteAllText($latestPath, $latestJson, (New-Object System.Text.UTF8Encoding($false)))
  Write-Host "  assinatura: $sigFile"
  Write-Host "  manifesto : $latestPath"
} else {
  Write-Host "[5/5] assinatura do updater pulada (use -SignUpdate)"
}

Write-Host ""
Write-Host "OK:"
Write-Host "  stage     : $stage"
if (Test-Path $installerPath) { Write-Host "  instalador: $installerPath" }
if (Test-Path (Join-Path $dist 'latest.json')) { Write-Host "  updater   : $(Join-Path $dist 'latest.json')" }
