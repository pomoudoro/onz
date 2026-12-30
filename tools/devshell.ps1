#requires -Version 5.1
<#
.SYNOPSIS
  ONZ devshell — inicializa o ambiente de build (MSVC + Windows SDK) nesta sessão do PowerShell.

.DESCRIPTION
  Resolve o toolchain x64 do MSVC (VS Build Tools 2022) e o Windows SDK em duas origens possíveis:
    1. SDK instalado em Windows Kits\10 (registro / ONZ_WINSDK_ROOT)
    2. SDK C++ via NuGet, extraído por tools/bootstrap_sdk.ps1 em %LOCALAPPDATA%\onz\winsdk-cpp

  Exporta INCLUDE, LIB, PATH e ONZ_MSVC_ROOT / ONZ_WINSDK_VER para a sessão atual e,
  opcionalmente, executa um comando.

.EXAMPLE
  . .\tools\devshell.ps1
  cmake --preset x64-release
  cmake --build --preset x64-release

.EXAMPLE
  .\tools\devshell.ps1 -Command "cmake --preset x64-release; cmake --build --preset x64-release"
#>
[CmdletBinding()]
param(
  [string]$Command,
  [string]$MsvcRoot,
  [string]$SdkRoot
)

$ErrorActionPreference = 'Stop'

function Resolve-OnzMsvcRoot {
  param([string]$Override)

  if ($Override) {
    if (Test-Path (Join-Path $Override 'bin\Hostx64\x64\cl.exe')) { return $Override }
    throw "MsvcRoot invalido: $Override"
  }
  if ($env:ONZ_MSVC_ROOT -and (Test-Path (Join-Path $env:ONZ_MSVC_ROOT 'bin\Hostx64\x64\cl.exe'))) {
    return $env:ONZ_MSVC_ROOT
  }

  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
  if (Test-Path $vswhere) {
    $inst = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null |
      Select-Object -First 1
    if ($inst) {
      $tools = Join-Path $inst 'VC\Tools\MSVC'
      if (Test-Path $tools) {
        $v = Get-ChildItem $tools -Directory | Sort-Object Name -Descending | Select-Object -First 1
        if ($v -and (Test-Path (Join-Path $v.FullName 'bin\Hostx64\x64\cl.exe'))) { return $v.FullName }
      }
    }
  }

  throw 'MSVC x64 nao encontrado. Instale "Visual Studio Build Tools 2022" com o workload de C++ ou passe -MsvcRoot.'
}

function Resolve-OnzWinSdk {
  param([string]$Override)

  # --- Layout A: Windows SDK instalado (Windows Kits\10) ---
  $roots = @()
  if ($Override) { $roots += $Override }
  if ($env:ONZ_WINSDK_ROOT) { $roots += $env:ONZ_WINSDK_ROOT }
  $reg = Get-ItemProperty 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows Kits\Installed Roots' -ErrorAction SilentlyContinue
  if ($reg -and $reg.KitsRoot10) { $roots += $reg.KitsRoot10 }

  foreach ($root in $roots) {
    $incRoot = Join-Path $root 'Include'
    if (-not (Test-Path $incRoot)) { continue }
    $verDir = Get-ChildItem $incRoot -Directory |
      Where-Object { $_.Name -match '^10\.0\.\d+\.\d+$' -and (Test-Path (Join-Path $_.FullName 'um\windows.h')) } |
      Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
    if (-not $verDir) { continue }
    $ver = $verDir.Name
    $libRoot = Join-Path $root "Lib\$ver"
    if (-not (Test-Path (Join-Path $libRoot 'um\x64\kernel32.lib'))) { continue }
    $inc = @(
      (Join-Path $incRoot "$ver\ucrt"),
      (Join-Path $incRoot "$ver\um"),
      (Join-Path $incRoot "$ver\shared")
    )
    $winrt = Join-Path $incRoot "$ver\winrt"
    if (Test-Path $winrt) { $inc += $winrt }
    return [pscustomobject]@{
      Kind    = 'installed'
      Version = $ver
      Include = $inc
      Lib     = @((Join-Path $libRoot 'ucrt\x64'), (Join-Path $libRoot 'um\x64'))
      Bin     = Join-Path $root "bin\$ver\x64"
    }
  }

  # --- Layout B: Windows SDK C++ via NuGet (%LOCALAPPDATA%\onz\winsdk-cpp) ---
  $baseRoot = if ($env:ONZ_WINSDK_NUGET) { $env:ONZ_WINSDK_NUGET } else { Join-Path $env:LOCALAPPDATA 'onz\winsdk-cpp\sdk' }
  $base = Join-Path $baseRoot 'microsoft.windows.sdk.cpp\c'
  $x64 = Join-Path $baseRoot 'microsoft.windows.sdk.cpp.x64\c'
  if ((Test-Path $base) -and (Test-Path $x64)) {
    $incRoot = Join-Path $base 'Include'
    $verDir = Get-ChildItem $incRoot -Directory -ErrorAction SilentlyContinue |
      Where-Object { Test-Path (Join-Path $_.FullName 'um\windows.h') } |
      Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
    if ($verDir -and (Test-Path (Join-Path $x64 'um\x64\kernel32.lib'))) {
      $ver = $verDir.Name
      $inc = @(
        (Join-Path $incRoot "$ver\ucrt"),
        (Join-Path $incRoot "$ver\um"),
        (Join-Path $incRoot "$ver\shared")
      )
      $winrt = Join-Path $incRoot "$ver\winrt"
      if (Test-Path $winrt) { $inc += $winrt }
      return [pscustomobject]@{
        Kind    = 'nuget'
        Version = $ver
        Include = $inc
        Lib     = @((Join-Path $x64 'ucrt\x64'), (Join-Path $x64 'um\x64'))
        Bin     = Join-Path $base "bin\$ver\x64"
      }
    }
  }

  throw 'Windows SDK nao encontrado. Rode tools/bootstrap_sdk.ps1 (NuGet, sem admin) ou instale o Windows SDK.'
}

$msvc = Resolve-OnzMsvcRoot -Override $MsvcRoot
$sdk  = Resolve-OnzWinSdk  -Override $SdkRoot

$env:ONZ_MSVC_ROOT = $msvc
$env:ONZ_WINSDK_VER = $sdk.Version
$env:INCLUDE = (@((Join-Path $msvc 'include')) + $sdk.Include) -join ';'
$env:LIB = (@((Join-Path $msvc 'lib\x64')) + $sdk.Lib) -join ';'

$pathParts = @()
$msvcBin = Join-Path $msvc 'bin\Hostx64\x64'
if (Test-Path $msvcBin) { $pathParts += $msvcBin }
if ($sdk.Bin -and (Test-Path $sdk.Bin)) { $pathParts += $sdk.Bin }

# cmake/ninja instalados via `python -m pip install --user cmake ninja`
$pyUserScripts = Join-Path $env:APPDATA 'Python\Python312\Scripts'
if (Test-Path $pyUserScripts) { $pathParts += $pyUserScripts }

# remove eventuais duplicatas do PATH atual
$current = ($env:PATH -split ';') | Where-Object { $_ -and ($pathParts -notcontains $_) }
$env:PATH = (@($pathParts) + $current) -join ';'

$msvcVer = Split-Path $msvc -Leaf
Write-Host ("ONZ devshell: MSVC {0} | Windows SDK {1} ({2})" -f $msvcVer, $sdk.Version, $sdk.Kind)

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
  Write-Warning 'cmake nao esta no PATH. Instale com: python -m pip install --user cmake ninja'
}
if (-not (Get-Command ninja -ErrorAction SilentlyContinue)) {
  Write-Warning 'ninja nao esta no PATH. Instale com: python -m pip install --user cmake ninja'
}

if ($Command) {
  Invoke-Expression $Command
  exit $LASTEXITCODE
}
