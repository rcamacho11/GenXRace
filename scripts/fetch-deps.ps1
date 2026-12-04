<#
.SYNOPSIS
Downloads the pinned third-party libraries and voice models GenXRace builds against.

  third_party\SDL3          SDL3 3.4.20, VC development package (joysticks, wheels, button boxes)
  third_party\miniaudio     miniaudio 0.11.26, single header (microphone and playback)
  third_party\whisper.cpp   whisper.cpp v1.9.6 source, built by CMake as a subproject (speech to text)
  third_party\sherpa-onnx   sherpa-onnx v2.0.3, Windows x64 shared Release build (Kokoro text to speech)
  models\ggml-base.en.bin   whisper base.en model
  models\kokoro-multi-lang-v1_0   Kokoro multi-lang v1.0 voice model

Everything lands in folders that are git-ignored. Files already present are kept, so the
script can be run again after an interrupted download. Uses curl.exe and tar.exe, which ship
with Windows 10 and 11.

.EXAMPLE
.\scripts\fetch-deps.ps1
.\scripts\fetch-deps.ps1 -NoModels
#>
param(
    [switch]$NoModels
)
$ErrorActionPreference = 'Stop'

$Root = Split-Path -Parent $PSScriptRoot
$Third = Join-Path $Root 'third_party'
$Models = Join-Path $Root 'models'
$Downloads = Join-Path $Third '_downloads'
New-Item -ItemType Directory -Force $Third, $Models, $Downloads | Out-Null

$SdlVersion = '3.4.20'
$MiniaudioVersion = '0.11.26'
$WhisperVersion = '1.9.6'
$SherpaVersion = '2.0.3'

function Get-File([string]$Url, [string]$Out) {
    if (Test-Path $Out) { Write-Host "Have $(Split-Path -Leaf $Out)"; return }
    Write-Host "Downloading $Url"
    $part = "$Out.part"
    # Windows PowerShell 5.1 turns anything a native tool writes to stderr into an error record,
    # so stop-on-error is lifted around each native call and the exit code is checked instead.
    $ErrorActionPreference = 'Continue'
    & curl.exe -sS -L --fail --retry 3 -C - -o $part $Url
    $code = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    if ($code -ne 0) { throw "Download failed: $Url" }
    Move-Item -Force $part $Out
}

# Unpacks straight into Dest, dropping the archive's top folder when Strip is 1. Nothing is
# moved afterwards, because OneDrive can hold a lock on a folder that was just written.
function Expand-Into([string]$Archive, [string]$Dest, [int]$Strip = 0) {
    New-Item -ItemType Directory -Force $Dest | Out-Null
    $ErrorActionPreference = 'Continue'
    & tar.exe -xf $Archive -C $Dest "--strip-components=$Strip"
    $code = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    if ($code -ne 0) { throw "Could not unpack $Archive" }
}

# SDL3
$sdlDir = Join-Path $Third 'SDL3'
if (-not (Test-Path (Join-Path $sdlDir 'cmake'))) {
    $zip = Join-Path $Downloads "SDL3-devel-$SdlVersion-VC.zip"
    Get-File "https://github.com/libsdl-org/SDL/releases/download/release-$SdlVersion/SDL3-devel-$SdlVersion-VC.zip" $zip
    Expand-Into $zip $sdlDir 1
}

# miniaudio
$maDir = Join-Path $Third 'miniaudio'
New-Item -ItemType Directory -Force $maDir | Out-Null
Get-File "https://raw.githubusercontent.com/mackron/miniaudio/$MiniaudioVersion/miniaudio.h" (Join-Path $maDir 'miniaudio.h')

# whisper.cpp
$whDir = Join-Path $Third 'whisper.cpp'
if (-not (Test-Path (Join-Path $whDir 'CMakeLists.txt'))) {
    $tgz = Join-Path $Downloads "whisper.cpp-$WhisperVersion.tar.gz"
    Get-File "https://github.com/ggml-org/whisper.cpp/archive/refs/tags/v$WhisperVersion.tar.gz" $tgz
    Expand-Into $tgz $whDir 1
}

# sherpa-onnx
$soDir = Join-Path $Third 'sherpa-onnx'
if (-not (Test-Path (Join-Path $soDir 'include'))) {
    $name = "sherpa-onnx-v$SherpaVersion-win-x64-shared-MD-Release"
    $tbz = Join-Path $Downloads "$name.tar.bz2"
    Get-File "https://github.com/k2-fsa/sherpa-onnx/releases/download/v$SherpaVersion/$name.tar.bz2" $tbz
    Expand-Into $tbz $soDir 1
}

if (-not $NoModels) {
    Get-File 'https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.en.bin' (Join-Path $Models 'ggml-base.en.bin')

    $kokoro = Join-Path $Models 'kokoro-multi-lang-v1_0'
    if (-not (Test-Path (Join-Path $kokoro 'model.onnx'))) {
        $tbz = Join-Path $Downloads 'kokoro-multi-lang-v1_0.tar.bz2'
        Get-File 'https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/kokoro-multi-lang-v1_0.tar.bz2' $tbz
        Expand-Into $tbz $Models
    }
}

Write-Host 'Dependencies ready in third_party\ and models\.'
