<#
.SYNOPSIS
  Instalador 1-Clique do Plugin COE Streamers Multistream para OBS Studio 33+ (Padrão Moderno ProgramData).
  Conforme https://obsproject.com/kb/legacy-plugin-locations
#>
param(
  [string]$DllUrl = "https://github.com/marcelomatz/obs-coe-multistream/releases/latest/download/obs-coe-multistream.dll",
  [switch]$Silent
)

$ErrorActionPreference = "Stop"

function Test-IsAdmin {
  $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
  $principal = New-Object Security.Principal.WindowsPrincipal($identity)
  return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

if (-not (Test-IsAdmin)) {
  Write-Host "Solicitando permissao de Administrador para instalar o plugin em ProgramData\obs-studio\plugins..." -ForegroundColor Cyan
  $argList = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "`"$PSCommandPath`"")
  if ($DllUrl) { $argList += @("-DllUrl", "`"$DllUrl`"") }
  if ($Silent) { $argList += "-Silent" }
  Start-Process powershell.exe -Verb RunAs -ArgumentList $argList -Wait
  exit $LASTEXITCODE
}

$pluginDir = Join-Path $env:ProgramData "obs-studio\plugins\obs-coe-multistream"
$localeDir = Join-Path $pluginDir "data\locale"
$destDll = Join-Path $pluginDir "obs-coe-multistream.dll"

# Localiza DLL local ou baixa do GitHub Release
$scriptDir = Split-Path -Parent $PSCommandPath
$localDll = Join-Path $scriptDir "obs-coe-multistream.dll"
$tempDll = Join-Path $env:TEMP "obs-coe-multistream.dll"
$sourceDll = $null

if (Test-Path $localDll) {
  $sourceDll = $localDll
} elseif ($DllUrl) {
  Write-Host "Baixando obs-coe-multistream.dll ..." -ForegroundColor Cyan
  Invoke-WebRequest -Uri $DllUrl -OutFile $tempDll -UseBasicParsing
  if (Test-Path $tempDll) { $sourceDll = $tempDll }
}

if (-not $sourceDll -or -not (Test-Path $sourceDll)) {
  Write-Host "[ERRO] Nao foi possivel obter obs-coe-multistream.dll." -ForegroundColor Red
  if (-not $Silent) { Read-Host "Pressione Enter para sair" }
  exit 1
}

# Fecha OBS se estiver aberto
$obsProc = Get-Process -Name "obs64" -ErrorAction SilentlyContinue
$obsExe = $null
if ($obsProc) {
  try { $obsExe = $obsProc[0].Path } catch {}
  Write-Host "OBS Studio aberto. Fechando para atualizar o plugin..." -ForegroundColor Yellow
  $obsProc | Stop-Process -Force
  Start-Sleep -Seconds 2
}

# Remove instalações antigas em caminhos legados
@(
  "$env:ProgramFiles\obs-studio\obs-plugins\64bit\obs-coe-multistream.dll",
  (Join-Path $pluginDir "bin\64bit\obs-coe-multistream.dll")
) | ForEach-Object {
  if (Test-Path $_) { Remove-Item -Force $_ -ErrorAction SilentlyContinue }
}

# Instala no padrão oficial OBS 33+
New-Item -ItemType Directory -Force -Path $localeDir | Out-Null
Copy-Item -Path $sourceDll -Destination $destDll -Force
'PluginName="COE Streamers Multistream"' | Set-Content -Encoding UTF8 (Join-Path $localeDir "en-US.ini")
'PluginName="COE Streamers Multistream"' | Set-Content -Encoding UTF8 (Join-Path $localeDir "pt-BR.ini")

Write-Host "[OK] Plugin instalado em: $destDll" -ForegroundColor Green

if ($obsExe -and (Test-Path $obsExe)) {
  Write-Host "Reabrindo OBS Studio..." -ForegroundColor Cyan
  Start-Process -FilePath $obsExe -WorkingDirectory (Split-Path -Parent $obsExe)
}

if (-not $Silent) { Read-Host "Pressione Enter para concluir" }
