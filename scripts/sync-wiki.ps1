<#
.SYNOPSIS
Copies docs/ into a local clone of the GenXRace GitHub wiki, with wiki page names and links.

.DESCRIPTION
docs/ stays the source of truth. This writes one wiki page per doc, plus Home, _Sidebar and
_Footer, into -WikiDir (a clone of https://github.com/<owner>/GenXRace.wiki.git). It only writes
files; committing and pushing the wiki is left to you.

.EXAMPLE
git clone https://github.com/rcamacho11/GenXRace.wiki.git ..\GenXRace.wiki
.\scripts\sync-wiki.ps1 -WikiDir ..\GenXRace.wiki
#>
param(
    [Parameter(Mandatory = $true)][string]$WikiDir,
    [string]$Repo = 'rcamacho11/GenXRace',
    [string]$Branch = 'main'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$docs = Join-Path $root 'docs'

if (-not (Test-Path (Join-Path $WikiDir '.git'))) {
    throw "$WikiDir is not a git clone of the wiki. Clone https://github.com/$Repo.wiki.git first."
}

# docs file -> wiki page name, in sidebar order
$pages = [ordered]@{
    'plan.md'           = 'Plan'
    'backend.md'        = 'Backend'
    'frontend.md'       = 'Frontend'
    'ai.md'             = 'AI-and-Voice'
    'database.md'       = 'Database'
    'race-knowledge.md' = 'Race-Knowledge'
    'ui-ux.md'          = 'UI-and-UX'
    'performance.md'    = 'Performance'
    'testing.md'        = 'Testing'
    'bugs.md'           = 'Bugs-and-Risks'
}

$blob = "https://github.com/$Repo/blob/$Branch"
$raw = "https://raw.githubusercontent.com/$Repo/$Branch"
$utf8 = New-Object System.Text.UTF8Encoding($false)

function Convert-Links([string]$text) {
    foreach ($file in $pages.Keys) {
        $name = $pages[$file]
        $text = $text.Replace("]($file)", "]($name)").Replace("]($file#", "]($name#")
    }
    # images and other repo files, relative to docs/
    $text = [regex]::Replace($text, '\]\(assets/([^)]+)\)', "]($raw/docs/assets/`$1)")
    $text = [regex]::Replace($text, '\]\(\.\./([^)]+)\)', "]($blob/`$1)")
    return $text
}

foreach ($file in $pages.Keys) {
    $src = Join-Path $docs $file
    if (-not (Test-Path $src)) { Write-Warning "Missing $src, skipped"; continue }
    $text = [IO.File]::ReadAllText($src, $utf8)
    $text = Convert-Links $text
    $text += "`n`n---`n_Source: [docs/$file]($blob/docs/$file). Edit it there, then run scripts/sync-wiki.ps1._`n"
    [IO.File]::WriteAllText((Join-Path $WikiDir "$($pages[$file]).md"), $text, $utf8)
    Write-Host "Wrote $($pages[$file]).md"
}

$rows = ($pages.Keys | ForEach-Object {
    $title = (Get-Content (Join-Path $docs $_) -TotalCount 1) -replace '^#\s*', ''
    "| [$($pages[$_] -replace '-', ' ')]($($pages[$_])) | $title |"
}) -join "`n"

$homePage = @"
# GenXRace wiki

**A race engineer in your ear for Assetto Corsa.** GenXRace reads the telemetry, calls one fix per corner on the next straight, answers your questions over push-to-talk, and shows you where the time went once you pit.

<p align="center"><img src="$raw/docs/assets/readme/screens/review-light.png" alt="GenXRace Review page" width="100%"></p>

Start with the [README]($blob/README.md) for screenshots, diagrams and setup. These pages go deeper.

| Page | What it covers |
|---|---|
$rows

## Principles

- **Lightweight first.** GenXRace must not cost Assetto Corsa frame rate.
- **Algorithm before AI.** Corner calls, deltas, tyre windows and when to speak are worked out in C++. Claude writes lap debriefs and answers questions, and is never on the path of a live call.
- **Everything local except Claude.** Audio, raw telemetry and sessions stay on the machine.
- **Read-only on Assetto Corsa.** Nothing is ever written into the game folder.
- **All cars, classes and tracks.** Read from the install, DLC and mods included.
"@

$sidebar = "### [GenXRace](Home)`n`n" + (($pages.Keys | ForEach-Object { "- [$($pages[$_] -replace '-', ' ')]($($pages[$_]))" }) -join "`n") + "`n`n[Repository](https://github.com/$Repo)`n"
$footer = "GenXRace · [README]($blob/README.md) · [MIT License]($blob/LICENSE)`n"

[IO.File]::WriteAllText((Join-Path $WikiDir 'Home.md'), $homePage + "`n", $utf8)
[IO.File]::WriteAllText((Join-Path $WikiDir '_Sidebar.md'), $sidebar, $utf8)
[IO.File]::WriteAllText((Join-Path $WikiDir '_Footer.md'), $footer, $utf8)
Write-Host "Wrote Home.md, _Sidebar.md, _Footer.md into $WikiDir"
