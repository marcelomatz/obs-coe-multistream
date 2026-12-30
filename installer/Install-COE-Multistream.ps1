<#
.SYNOPSIS
  Instalador 1-Clique do Plugin COE Streamers Multistream (obs-coe-multistream.dll) para OBS Studio 30+.
#>
param(
  [string]$DllUrl = "",
  [switch]$Silent
)

$ErrorActionPreference = "Stop"

function Test-IsAdmin {
  $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
  $principal = New-Object Security.Principal.WindowsPrincipal($identity)
  return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

# Reexecuta com elevação UAC se necessário para gravar em Program Files
if (-not (Test-IsAdmin)) {
  Write-Host "Solicitando permissao de Administrador para instalar o plugin na pasta do OBS Studio..." -ForegroundColor Cyan
  $argList = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "`"$PSCommandPath`"")
  if ($DllUrl) { $argList += @("-DllUrl", "`"$DllUrl`"") }
  if ($Silent) { $argList += "-Silent" }
  Start-Process powershell.exe -Verb RunAs -ArgumentList $argList -Wait
  exit $LASTEXITCODE
}

Write-Host ""
Write-Host "=====================================================" -ForegroundColor Magenta
Write-Host "  COE Streamers — Instalador 1-Clique OBS Multistream" -ForegroundColor Cyan
Write-Host "=====================================================" -ForegroundColor Magenta
Write-Host ""

# 1. Detecta a pasta do OBS Studio automaticamente
$obsBase = $null
try {
  $regVal = (Get-ItemProperty -Path "HKLM:\SOFTWARE\OBS Studio" -ErrorAction SilentlyContinue)."(default)"
  if ($regVal -and (Test-Path $regVal)) { $obsBase = $regVal }
} catch {}

if (-not $obsBase) {
  $candidates = @(
    "$env:ProgramFiles\obs-studio",
    "${env:ProgramFiles(x86)}\obs-studio",
    "$env:LOCALAPPDATA\Programs\obs-studio"
  )
  foreach ($c in $candidates) {
    if (Test-Path (Join-Path $c "obs-plugins\64bit")) {
      $obsBase = $c
      break
    }
  }
}

if (-not $obsBase) {
  Write-Host "[ERRO] OBS Studio nao encontrado automaticamente." -ForegroundColor Red
  Write-Host "Instale o OBS Studio 30+ (https://obsproject.com) e execute novamente." -ForegroundColor Yellow
  if (-not $Silent) { Read-Host "Pressione Enter para sair" }
  exit 1
}

$pluginDir = Join-Path $obsBase "obs-plugins\64bit"
$destDll = Join-Path $pluginDir "obs-coe-multistream.dll"
Write-Host "[OK] OBS Studio detectado em: $obsBase" -ForegroundColor Green

# 2. Localiza a DLL (local ao lado do script OU baixada da URL)
$scriptDir = Split-Path -Parent $PSCommandPath
$localDll = Join-Path $scriptDir "obs-coe-multistream.dll"
$tempDll = Join-Path $env:TEMP "obs-coe-multistream.dll"
$sourceDll = $null

if (Test-Path $localDll) {
  $sourceDll = $localDll
} elseif ($DllUrl) {
  Write-Host "Baixando obs-coe-multistream.dll de $DllUrl ..." -ForegroundColor Cyan
  Invoke-WebRequest -Uri $DllUrl -OutFile $tempDll -UseBasicParsing
  if (Test-Path $tempDll) { $sourceDll = $tempDll }
}

if (-not $sourceDll -or -not (Test-Path $sourceDll)) {
  Write-Host "[AVISO] Binario compilado obs-coe-multistream.dll nao encontrado." -ForegroundColor Yellow
  Write-Host "Gere o binario via GitHub Actions (.github/workflows/build-obs-plugin.yml) ou coloque obs-coe-multistream.dll na mesma pasta deste instalador." -ForegroundColor Gray
  if (-not $Silent) { Read-Host "Pressione Enter para sair" }
  exit 2
}

# 3. Se o OBS estiver aberto, fecha com segurança antes de substituir a DLL
$obsProc = Get-Process -Name "obs64" -ErrorAction SilentlyContinue
$wasRunning = $false
if ($obsProc) {
  $wasRunning = $true
  Write-Host "OBS Studio esta aberto. Fechando para aplicar o plugin..." -ForegroundColor Yellow
  $obsProc | Stop-Process -Force
  Start-Sleep -Seconds 2
}

# 4. Copia a DLL para obs-plugins\64bit
New-Item -ItemType Directory -Force -Path $pluginDir | Out-Null
Copy-Item -Path $sourceDll -Destination $destDll -Force
Write-Host "[OK] Plugin instalado com sucesso em: $destDll" -ForegroundColor Green

# 5. Reabre o OBS se ele estava rodando
if ($wasRunning) {
  $obsExe = Join-Path $obsBase "bin\64bit\obs64.exe"
  if (Test-Path $obsExe) {
    Write-Host "Reabrindo OBS Studio..." -ForegroundColor Cyan
    Start-Process -FilePath $obsExe -WorkingDirectory (Split-Path -Parent $obsExe)
  }
}

Write-Host ""
Write-Host "Pronto! Volte ao COE Streamers (/painel/multistream) e clique em 'Sincronizar no OBS'." -ForegroundColor Green
if (-not $Silent) { Read-Host "Pressione Enter para concluir" }
