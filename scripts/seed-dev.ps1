<#
.SYNOPSIS
Resets a GenXRace profile to the dev data set and starts GenXRace on it.

Data goes to %LOCALAPPDATA%\GenXRace\profiles\<Profile>\. The real %LOCALAPPDATA%\GenXRace
folder is never touched. Close GenXRace on that profile first. See docs/testing.md.

.EXAMPLE
.\scripts\seed-dev.ps1
.\scripts\seed-dev.ps1 -Profile demo
.\scripts\seed-dev.ps1 -NoLaunch
#>
param(
    [ValidatePattern('^[a-z0-9-]{1,32}$')]
    [string]$Profile = 'dev',
    [switch]$NoLaunch
)
$ErrorActionPreference = 'Stop'

$Root = Split-Path -Parent $PSScriptRoot
$Build = Join-Path $Root 'build'
$seed = Join-Path $Build 'genxrace-seed.exe'
$app = Join-Path $Build 'GenXRace.exe'

foreach ($exe in @($seed, $app)) {
    if (-not (Test-Path $exe)) { throw "$exe not found. Run .\build.ps1 first." }
}

& $seed --profile $Profile
switch ($LASTEXITCODE) {
    0 { }
    3 { throw "GenXRace has the '$Profile' profile open. Close it and run this again." }
    default { throw "genxrace-seed failed with exit code $LASTEXITCODE" }
}

if (-not $NoLaunch) {
    Start-Process -FilePath $app -ArgumentList @('--profile', $Profile)
    Write-Host "Started GenXRace ($Profile)."
}
