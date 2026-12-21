# Packages Hero RTS for Windows (Win64). Run on a Windows machine with Unreal Engine 5.8.
# Usage: scripts\windows\package.ps1 [-Config Development|Shipping] [-EngineRoot <path>] [-OutDir <path>]
param(
    [ValidateSet('Development', 'Shipping')] [string]$Config = 'Shipping',
    [string]$EngineRoot = $env:UE_ROOT,
    [string]$OutDir
)
$ErrorActionPreference = 'Stop'
$Repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
if (-not $OutDir) { $OutDir = Join-Path $Repo "Saved\Packages\$Config" }

if (-not $EngineRoot) {
    $EngineRoot = (Get-ItemProperty 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.8' -ErrorAction SilentlyContinue).InstalledDirectory
}
if (-not $EngineRoot) { throw 'Unreal Engine 5.8 not found. Install it, or pass -EngineRoot.' }
$RunUat = Join-Path $EngineRoot 'Engine\Build\BatchFiles\RunUAT.bat'
if (-not (Test-Path $RunUat)) { throw "RunUAT.bat not found under $EngineRoot" }

# Without Git LFS the art files are small text pointers, and the cook fails or ships placeholder shapes.
$Sample = Join-Path $Repo 'Content\Art\Weapons\SM_SteelAxe.uasset'
if ((Get-Content $Sample -TotalCount 1) -like 'version https://git-lfs*') {
    throw 'Art files are Git LFS pointers. Run: git lfs install; git lfs pull'
}

& $RunUat BuildCookRun "-project=$Repo\HeroRTS.uproject" -noP4 -utf8output -unattended `
    -platform=Win64 "-clientconfig=$Config" -build -cook -stage -pak -iostore -prereqs `
    -archive "-archivedirectory=$OutDir"
if ($LASTEXITCODE -ne 0) { throw "Packaging failed (exit $LASTEXITCODE)" }
Write-Host "Packaged $Config build: $OutDir\Windows"
