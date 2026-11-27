<#
.SYNOPSIS
  Genere share/windows/keepassxc.ico (icone de KEEGO : cle blanche sur carre arrondi bleu).
  Dessin identique a share/icons/application/scalable/apps/keepassxc.svg (aucun outil externe requis).
#>
param([string]$Out = (Join-Path $PSScriptRoot '..\..\share\windows\keepassxc.ico'))
Add-Type -AssemblyName System.Drawing
$sizes = 16, 24, 32, 48, 64, 128, 256

function New-RoundedRect([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $p = New-Object Drawing.Drawing2D.GraphicsPath
    $d = 2 * $r
    $p.AddArc($x, $y, $d, $d, 180, 90); $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure(); return $p
}

function New-IconPng([int]$s) {
    $f = $s / 128.0
    $bmp = New-Object Drawing.Bitmap $s, $s, ([Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'HighQuality'; $g.Clear([Drawing.Color]::Transparent)
    $path = New-RoundedRect (4 * $f) (4 * $f) (120 * $f) (120 * $f) (28 * $f)
    $rect = New-Object Drawing.RectangleF (4 * $f), (4 * $f), (120 * $f), (120 * $f)
    $bg = New-Object Drawing.Drawing2D.LinearGradientBrush $rect, ([Drawing.Color]::FromArgb(255, 0x5A, 0xAE, 0xFF)), ([Drawing.Color]::FromArgb(255, 0x0A, 0x64, 0xE8)), 90
    $g.FillPath($bg, $path)
    # soft top highlight
    $g.SetClip($path)
    $hl = New-Object Drawing.RectangleF (4 * $f), (4 * $f), (120 * $f), (60 * $f)
    $gl = New-Object Drawing.Drawing2D.LinearGradientBrush $hl, ([Drawing.Color]::FromArgb(70, 255, 255, 255)), ([Drawing.Color]::FromArgb(0, 255, 255, 255)), 90
    $g.FillRectangle($gl, $hl); $g.ResetClip()
    # white key
    $pen = New-Object Drawing.Pen ([Drawing.Color]::White), (11 * $f)
    $pen.StartCap = 'Round'; $pen.EndCap = 'Round'; $pen.LineJoin = 'Round'
    $g.DrawEllipse($pen, (47 - 20) * $f, (49 - 20) * $f, 40 * $f, 40 * $f)
    $g.DrawLine($pen, 62 * $f, 64 * $f, 97 * $f, 99 * $f)
    $g.DrawLine($pen, 83 * $f, 85 * $f, 93 * $f, 75 * $f)
    $g.DrawLine($pen, 91 * $f, 93 * $f, 101 * $f, 83 * $f)
    $g.FillEllipse([Drawing.Brushes]::White, (47 - 5) * $f, (49 - 5) * $f, 10 * $f, 10 * $f)
    $g.Dispose()
    $ms = New-Object IO.MemoryStream
    $bmp.Save($ms, [Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
    return , $ms.ToArray()
}

$images = foreach ($s in $sizes) { , (New-IconPng $s) }
$fs = [IO.File]::Create($Out)
$bw = New-Object IO.BinaryWriter $fs
$bw.Write([uint16]0); $bw.Write([uint16]1); $bw.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $s = $sizes[$i]; $len = $images[$i].Length
    $bw.Write([byte]($(if ($s -ge 256) { 0 } else { $s }))); $bw.Write([byte]($(if ($s -ge 256) { 0 } else { $s })))
    $bw.Write([byte]0); $bw.Write([byte]0); $bw.Write([uint16]1); $bw.Write([uint16]32)
    $bw.Write([uint32]$len); $bw.Write([uint32]$offset); $offset += $len
}
foreach ($img in $images) { $bw.Write($img) }
$bw.Close(); $fs.Close()
Write-Host "ICO ecrit : $Out ($($sizes -join ', '))"
