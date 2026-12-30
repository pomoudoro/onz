#requires -Version 5.1
<#
.SYNOPSIS
  Baixa e extrai o Windows SDK C++ (headers + libs x64) via NuGet, sem admin.

.DESCRIPTION
  Pacotes oficiais da Microsoft no NuGet:
    - Microsoft.Windows.SDK.CPP      (headers, crt/um/shared/winrt, bin x64)
    - Microsoft.Windows.SDK.CPP.x64  (libs ucrt/um x64)

  Extrai para %LOCALAPPDATA%\onz\winsdk-cpp\sdk (ou -Dest). O tools/devshell.ps1
  detecta esse layout automaticamente.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\bootstrap_sdk.ps1
#>
[CmdletBinding()]
param(
  [string]$Version = '10.0.26100.9457',
  [string]$Dest = (Join-Path $env:LOCALAPPDATA 'onz\winsdk-cpp'),
  [switch]$Force
)

$ErrorActionPreference = 'Stop'

$basePkg = 'microsoft.windows.sdk.cpp'
$x64Pkg  = 'microsoft.windows.sdk.cpp.x64'
$sdkDir  = Join-Path $Dest 'sdk'
$pkgsDir = Join-Path $Dest 'pkgs'
$marker  = Join-Path $sdkDir "$basePkg\c\Include"

function Test-OnzSdkPresent {
  if (-not (Test-Path $marker)) { return $false }
  $hasHeader = Get-ChildItem $marker -Directory -ErrorAction SilentlyContinue |
    Where-Object { Test-Path (Join-Path $_.FullName 'um\windows.h') } | Select-Object -First 1
  $hasLib = Test-Path (Join-Path $sdkDir "$x64Pkg\c\um\x64\kernel32.lib")
  return [bool]($hasHeader -and $hasLib)
}

if ((Test-OnzSdkPresent) -and -not $Force) {
  Write-Host "Windows SDK C++ (NuGet) ja presente em $sdkDir"
  exit 0
}

New-Item -ItemType Directory -Force -Path $pkgsDir | Out-Null

$curl = Get-Command curl.exe -ErrorAction SilentlyContinue
if (-not $curl) { throw 'curl.exe nao encontrado (Windows 10 1803+ traz curl.exe).' }
$tar = Get-Command tar.exe -ErrorAction SilentlyContinue
if (-not $tar) { throw 'tar.exe nao encontrado (Windows 10 1803+ traz tar.exe).' }

foreach ($pkg in @($basePkg, $x64Pkg)) {
  $url = "https://api.nuget.org/v3-flatcontainer/$pkg/$Version/$pkg.$Version.nupkg"
  $zip = Join-Path $pkgsDir "$pkg.$Version.zip"
  if ($Force -or -not (Test-Path $zip) -or (Get-Item $zip).Length -lt 1000000) {
    Write-Host "Baixando $pkg $Version ..."
    & curl.exe -sSL --retry 3 -o $zip $url
    if ($LASTEXITCODE -ne 0) { throw "Falha ao baixar $url" }
  }
  $target = Join-Path $sdkDir $pkg
  if (Test-Path $target) { Remove-Item -Recurse -Force $target }
  New-Item -ItemType Directory -Force -Path $target | Out-Null
  Write-Host "Extraindo $pkg ..."
  & tar.exe -xf $zip -C $target
  if ($LASTEXITCODE -ne 0) { throw "Falha ao extrair $zip" }
}

if (-not (Test-OnzSdkPresent)) { throw "Extracao incompleta em $sdkDir" }
Write-Host "OK: Windows SDK C++ $Version em $sdkDir"
