<#
.SYNOPSIS
Renders assets/genxrace-app-icon.svg to genxrace.ico (16 to 256 px, for the exe, taskbar and
window) and genxrace-app-icon.png (256 px, for the NavRail).

.DESCRIPTION
Microsoft Edge draws the SVG, because Qt Svg has no textPath and the binary ring needs it.
System.Drawing scales the 1024 px render down and the ICO is written with PNG entries.
Run after make-icons.js whenever the icon changes:  powershell -File assets\make-ico.ps1
#>
param(
    [string]$Edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe"
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$dir = $PSScriptRoot
$svg = Join-Path $dir 'genxrace-app-icon.svg'
$icoPath = Join-Path $dir 'genxrace.ico'
$pngPath = Join-Path $dir 'genxrace-app-icon.png'
$sizes = 16, 24, 32, 48, 64, 128, 256

if (-not (Test-Path $Edge)) { throw "Microsoft Edge not found at $Edge" }

$tmp = Join-Path ([IO.Path]::GetTempPath()) ("genxrace-icon-" + [guid]::NewGuid())
New-Item -ItemType Directory $tmp | Out-Null
try {
    $html = Join-Path $tmp 'icon.html'
    $big = Join-Path $tmp 'icon-1024.png'
    $svgUri = ([Uri]$svg).AbsoluteUri
    $page = "<html><body style='margin:0;background:transparent'><img src='$svgUri' width='1024' height='1024' style='display:block'></body></html>"
    [IO.File]::WriteAllText($html, $page)

    $edgeArgs = @(
        '--headless', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=1',
        '--default-background-color=00000000', '--allow-file-access-from-files',
        '--window-size=1024,1024', "--user-data-dir=`"$tmp\profile`"", "--screenshot=`"$big`"",
        ([Uri]$html).AbsoluteUri
    )
    Start-Process -FilePath $Edge -ArgumentList $edgeArgs -Wait -NoNewWindow
    if (-not (Test-Path $big)) { throw 'Edge did not write the render' }

    $source = [System.Drawing.Bitmap]::FromFile($big)
    $entries = @()
    try {
        foreach ($n in $sizes) {
            $bmp = New-Object System.Drawing.Bitmap($n, $n, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
            $g = [System.Drawing.Graphics]::FromImage($bmp)
            $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
            $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
            $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
            $g.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
            $g.Clear([System.Drawing.Color]::Transparent)
            $g.DrawImage($source, 0, 0, $n, $n)
            $g.Dispose()
            $ms = New-Object IO.MemoryStream
            $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
            if ($n -eq 256) { $bmp.Save($pngPath, [System.Drawing.Imaging.ImageFormat]::Png) }
            $bmp.Dispose()
            $entries += , @($n, $ms.ToArray())
        }
    } finally {
        $source.Dispose()
    }

    # ICONDIR, then one ICONDIRENTRY per size, then the PNG data.
    $out = New-Object IO.MemoryStream
    $w = New-Object IO.BinaryWriter($out)
    $w.Write([UInt16]0); $w.Write([UInt16]1); $w.Write([UInt16]$entries.Count)
    $offset = 6 + 16 * $entries.Count
    foreach ($e in $entries) {
        $n = $e[0]; $data = $e[1]
        $dim = if ($n -ge 256) { 0 } else { $n }
        $w.Write([Byte]$dim); $w.Write([Byte]$dim); $w.Write([Byte]0); $w.Write([Byte]0)
        $w.Write([UInt16]1); $w.Write([UInt16]32)
        $w.Write([UInt32]$data.Length); $w.Write([UInt32]$offset)
        $offset += $data.Length
    }
    foreach ($e in $entries) { $w.Write([byte[]]$e[1]) }
    $w.Flush()
    [IO.File]::WriteAllBytes($icoPath, $out.ToArray())
    $w.Dispose()
    Write-Host "Wrote $icoPath ($($sizes -join ', ') px) and $pngPath"
} finally {
    Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
}
