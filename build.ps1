<#
.SYNOPSIS
Builds GenXRace into build\: loads the VS 2022 x64 environment, configures with Ninja against
Qt 6.8.3, builds, and copies the Qt runtime next to GenXRace.exe with windeployqt.

.EXAMPLE
.\build.ps1
.\build.ps1 -Config Debug
.\build.ps1 -Clean
#>
param(
    [ValidateSet('Release', 'Debug', 'RelWithDebInfo')]
    [string]$Config = 'Release',
    [switch]$Clean
)
$ErrorActionPreference = 'Stop'

$Root = $PSScriptRoot
$Build = Join-Path $Root 'build'
$QtDir = 'C:\Qt\6.8.3\msvc2022_64'

function Find-Tool([string]$Name, [string[]]$Candidates) {
    foreach ($c in $Candidates) { if ($c -and (Test-Path $c)) { return (Resolve-Path $c).Path } }
    $cmd = Get-Command $Name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "$Name not found"
}

function Import-VsEnvironment {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vsPath = $null
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    }
    if (-not $vsPath) { $vsPath = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools" }
    $vcvars = Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat'
    if (-not (Test-Path $vcvars)) { throw "vcvars64.bat not found under $vsPath" }

    $script = Join-Path ([IO.Path]::GetTempPath()) ("genxrace-vcvars-" + [guid]::NewGuid() + '.cmd')
    [IO.File]::WriteAllText($script, "@call `"$vcvars`" >nul 2>&1`r`n@if errorlevel 1 exit /b 1`r`n@set`r`n")
    try {
        $lines = & cmd.exe /d /c $script
        if ($LASTEXITCODE -ne 0) { throw 'vcvars64.bat failed' }
    } finally {
        Remove-Item $script -ErrorAction SilentlyContinue
    }
    foreach ($line in $lines) {
        if ($line -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
    }
}

# Pick CMake and Ninja before vcvars puts the copies bundled with Visual Studio first on PATH.
$cmake = Find-Tool 'cmake' @("$env:ProgramFiles\CMake\bin\cmake.exe")
$wingetNinja = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\Ninja-build.Ninja*\ninja.exe" -ErrorAction SilentlyContinue |
    Select-Object -First 1 -ExpandProperty FullName
$ninja = Find-Tool 'ninja' @("$env:LOCALAPPDATA\Microsoft\WinGet\Links\ninja.exe", $wingetNinja)

Import-VsEnvironment

# From here on every native tool is checked by its exit code. Windows PowerShell 5.1 turns a
# warning on stderr into an error record when output is redirected, so do not stop on those.
$ErrorActionPreference = 'Continue'

if ($Clean -and (Test-Path $Build)) {
    Write-Host 'Removing build\'
    Remove-Item -Recurse -Force $Build
}

& $cmake -S $Root -B $Build -G Ninja "-DCMAKE_BUILD_TYPE=$Config" "-DCMAKE_PREFIX_PATH=$QtDir" "-DCMAKE_MAKE_PROGRAM=$ninja"
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }

& $cmake --build $Build
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }

$deployMode = if ($Config -eq 'Debug') { '--debug' } else { '--release' }
& (Join-Path $QtDir 'bin\windeployqt.exe') $deployMode --qmldir (Join-Path $Root 'qml') `
    --no-translations --no-system-d3d-compiler --no-opengl-sw --no-compiler-runtime `
    (Join-Path $Build 'GenXRace.exe')
if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed' }

# genxrace-seed.exe (dev tool, docs/testing.md) shares the runtime; this adds anything it needs.
& (Join-Path $QtDir 'bin\windeployqt.exe') $deployMode `
    --no-translations --no-system-d3d-compiler --no-opengl-sw --no-compiler-runtime `
    (Join-Path $Build 'genxrace-seed.exe')
if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed for genxrace-seed.exe' }

Write-Host "Built $(Join-Path $Build 'GenXRace.exe') ($Config). Run the unit tests with: ctest --test-dir build"
