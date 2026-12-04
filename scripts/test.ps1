<#
.SYNOPSIS
Runs both GenXRace gates: build.ps1, then ctest. Prints where the UI screenshots went.

.EXAMPLE
.\scripts\test.ps1
.\scripts\test.ps1 -Filter tst_ui
.\scripts\test.ps1 -NoBuild
#>
param(
    [ValidateSet('Release', 'Debug', 'RelWithDebInfo')]
    [string]$Config = 'Release',
    [string]$Filter = '',
    [switch]$NoBuild
)
$ErrorActionPreference = 'Stop'

$Root = Split-Path -Parent $PSScriptRoot
$Build = Join-Path $Root 'build'

if (-not $NoBuild) {
    & (Join-Path $Root 'build.ps1') -Config $Config
}

$ctestArgs = @('--test-dir', $Build, '--output-on-failure')
if ($Filter) { $ctestArgs += @('-R', $Filter) }

# ctest ships with CMake; it is not on PATH until vcvars has run, so look for it next to cmake.
$ctest = "$env:ProgramFiles\CMake\bin\ctest.exe"
if (-not (Test-Path $ctest)) {
    $cmd = Get-Command ctest -ErrorAction SilentlyContinue
    if (-not $cmd) { throw 'ctest not found. Install CMake 4.4 or later.' }
    $ctest = $cmd.Source
}

$ErrorActionPreference = 'Continue'
& $ctest @ctestArgs
$code = $LASTEXITCODE

$shots = Join-Path $Build 'tests\screenshots'
if (Test-Path $shots) { Write-Host "Screenshots: $shots" }

if ($code -ne 0) { throw "ctest failed with exit code $code" }
if ($NoBuild) { Write-Host 'ctest passed. build.ps1 was skipped (-NoBuild).' }
else { Write-Host 'Both gates passed: build.ps1 and ctest.' }
