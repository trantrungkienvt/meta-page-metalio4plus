param(
    [ValidateSet("", "release", "performance", "diagnostic", "stages")]
    [string]$Mode = ""
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $RepoRoot

if (-not (Get-Command idf.py -ErrorAction SilentlyContinue)) {
    Write-Error "Activate an ESP-IDF 6.1 PowerShell environment first (idf.py not found in PATH)."
}

$BuildDir = if ($Mode) { Join-Path $RepoRoot "build\firmware-metalio4plus-$Mode" } else { Join-Path $RepoRoot "firmware\build-metalio4plus" }
$SdkConfig = Join-Path $BuildDir "sdkconfig"
$Defaults = Join-Path $RepoRoot "firmware\board_metalio_e_ink4_plus\sdkconfig.defaults"
if ($Mode) {
    $Defaults = "$Defaults;$(Join-Path $RepoRoot "firmware\configs\$Mode.defaults")"
}

idf.py -C firmware -B $BuildDir `
    -D "PICO_PAGE_BOARD=metalio_e_ink4_plus" `
    -D "SDKCONFIG=$SdkConfig" `
    -D "SDKCONFIG_DEFAULTS=$Defaults" `
    reconfigure build
