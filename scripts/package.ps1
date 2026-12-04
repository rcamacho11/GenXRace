<#
.SYNOPSIS
Builds GenXRace in Release and puts a self-contained copy in one folder: GenXRace.exe, the Qt
runtime, the third-party DLLs and the voice models. Dev tools (genxrace-seed, engineer-check) and
tests are left out. Optionally adds a GenXRace shortcut to the desktop.

The folder defaults to %LOCALAPPDATA%\Programs\GenXRace, outside OneDrive, because the voice
models are about 480 MB.

.EXAMPLE
.\scripts\package.ps1
.\scripts\package.ps1 -Shortcut
.\scripts\package.ps1 -Dest D:\Apps\GenXRace -NoBuild
#>
param(
    [string]$Dest = (Join-Path $env:LOCALAPPDATA 'Programs\GenXRace'),
    [switch]$NoBuild,
    [switch]$Shortcut
)
$ErrorActionPreference = 'Stop'

$Root = Split-Path -Parent $PSScriptRoot
$Build = Join-Path $Root 'build'
$Third = Join-Path $Root 'third_party'
$Models = Join-Path $Root 'models'
$QtDir = 'C:\Qt\6.8.3\msvc2022_64'

if (-not $NoBuild) {
    & (Join-Path $Root 'build.ps1') -Config Release
}
$exe = Join-Path $Build 'GenXRace.exe'
if (-not (Test-Path $exe)) { throw "No $exe. Build first." }

# Only ever replace a folder that holds GenXRace or nothing at all.
if (Test-Path $Dest) {
    $existing = Get-ChildItem $Dest -Force
    if ($existing.Count -gt 0 -and -not (Test-Path (Join-Path $Dest 'GenXRace.exe'))) {
        throw "$Dest is not empty and holds no GenXRace.exe; pick another -Dest."
    }
    Get-Process GenXRace -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$Dest*" } | ForEach-Object {
        throw "GenXRace is running from $Dest. Close it first."
    }
    Remove-Item -Recurse -Force $Dest
}
New-Item -ItemType Directory -Force $Dest | Out-Null

Copy-Item $exe $Dest
$ErrorActionPreference = 'Continue'
& (Join-Path $QtDir 'bin\windeployqt.exe') --release --qmldir (Join-Path $Root 'qml') `
    --no-translations --no-system-d3d-compiler --no-opengl-sw --no-compiler-runtime `
    (Join-Path $Dest 'GenXRace.exe') | Out-Null
$code = $LASTEXITCODE
$ErrorActionPreference = 'Stop'
if ($code -ne 0) { throw 'windeployqt failed' }

# Third-party runtime
foreach ($dll in @(
        "$Third\SDL3\lib\x64\SDL3.dll",
        "$Third\sherpa-onnx\lib\sherpa-onnx-c-api.dll",
        "$Third\sherpa-onnx\lib\onnxruntime.dll",
        "$Third\sherpa-onnx\lib\onnxruntime_providers_shared.dll")) {
    if (Test-Path $dll) { Copy-Item $dll $Dest } else { Write-Warning "Missing $dll" }
}

# Voice models: whisper base.en, and only the English files of Kokoro.
$destModels = Join-Path $Dest 'models'
New-Item -ItemType Directory -Force $destModels | Out-Null
if (Test-Path "$Models\ggml-base.en.bin") { Copy-Item "$Models\ggml-base.en.bin" $destModels }
else { Write-Warning 'No whisper model: push-to-talk will say which file is missing' }
$kokoro = Join-Path $Models 'kokoro-multi-lang-v1_0'
if (Test-Path "$kokoro\model.onnx") {
    $destKokoro = Join-Path $destModels 'kokoro-multi-lang-v1_0'
    New-Item -ItemType Directory -Force $destKokoro | Out-Null
    foreach ($f in 'model.onnx', 'voices.bin', 'tokens.txt', 'lexicon-us-en.txt', 'LICENSE') {
        Copy-Item (Join-Path $kokoro $f) $destKokoro
    }
} else { Write-Warning 'No Kokoro model: calls will show as text only' }

# Licences of what ships
$lic = Join-Path $Dest 'licenses'
New-Item -ItemType Directory -Force $lic | Out-Null
$licenses = @{
    'TitilliumWeb-OFL.txt'           = "$Root\assets\fonts\OFL-TitilliumWeb.txt"
    'MaterialSymbols-Apache-2.0.txt' = "$Root\assets\fonts\LICENSE-MaterialSymbols.txt"
    'SDL3.txt'                       = "$Third\SDL3\LICENSE.txt"
    'whisper.cpp.txt'                = "$Third\whisper.cpp\LICENSE"
    'Kokoro.txt'                     = "$kokoro\LICENSE"
}
foreach ($name in $licenses.Keys) {
    if (Test-Path $licenses[$name]) { Copy-Item $licenses[$name] (Join-Path $lic $name) }
}

if ($Shortcut) {
    $desktop = [Environment]::GetFolderPath('Desktop')
    $link = Join-Path $desktop 'GenXRace.lnk'
    $shell = New-Object -ComObject WScript.Shell
    $s = $shell.CreateShortcut($link)
    $s.TargetPath = Join-Path $Dest 'GenXRace.exe'
    $s.WorkingDirectory = $Dest
    $s.IconLocation = (Join-Path $Dest 'GenXRace.exe') + ',0'
    $s.Description = 'GenXRace, a race engineer for Assetto Corsa'
    $s.Save()
    Write-Host "Shortcut: $link"
}

$size = (Get-ChildItem $Dest -Recurse | Measure-Object -Property Length -Sum).Sum / 1MB
Write-Host ("GenXRace packaged in {0} ({1:N0} MB)" -f $Dest, $size)
