<#
.SYNOPSIS
  Genere les icones de l'extension KEEGO Browser (PNG et SVG) a partir du dessin de l'icone de KEEGO
  (cle blanche sur carre arrondi bleu, voir share/icons/application/scalable/apps/keepassxc.svg).
  Aucun outil externe : GDI+ pour les PNG, texte pour les SVG.
#>
param([string]$Ext = (Join-Path $PSScriptRoot '..\..\browser-extension\extension'))
Add-Type -AssemblyName System.Drawing
$Ext = (Resolve-Path $Ext).Path
$icons = Join-Path $Ext 'icons'

# Etats : normal, locked (gris), cross (badge rouge), bang (badge orange)
# Styles : colored (fond bleu), dark (cle noire, sans fond), light (cle blanche, sans fond)
function New-Path([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $p = New-Object Drawing.Drawing2D.GraphicsPath; $d = 2 * $r
    $p.AddArc($x, $y, $d, $d, 180, 90); $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure(); return $p
}
function Color($hex, $a = 255) { [Drawing.Color]::FromArgb($a, [Convert]::ToInt32($hex.Substring(1, 2), 16), [Convert]::ToInt32($hex.Substring(3, 2), 16), [Convert]::ToInt32($hex.Substring(5, 2), 16)) }

function Save-Png([int]$s, [string]$style, [string]$state, [string]$file) {
    $f = $s / 128.0
    $bmp = New-Object Drawing.Bitmap $s, $s, ([Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'HighQuality'; $g.Clear([Drawing.Color]::Transparent)
    $keyColor = [Drawing.Color]::White
    if ($style -eq 'colored') {
        $top = '#5AAEFF'; $bot = '#0A64E8'
        if ($state -eq 'locked') { $top = '#A9B1BC'; $bot = '#5E6672' }
        $path = New-Path (4 * $f) (4 * $f) (120 * $f) (120 * $f) (28 * $f)
        $rect = New-Object Drawing.RectangleF (4 * $f), (4 * $f), (120 * $f), (120 * $f)
        $bg = New-Object Drawing.Drawing2D.LinearGradientBrush $rect, (Color $top), (Color $bot), 90
        $g.FillPath($bg, $path)
        $g.SetClip($path)
        $hl = New-Object Drawing.RectangleF (4 * $f), (4 * $f), (120 * $f), (60 * $f)
        $gl = New-Object Drawing.Drawing2D.LinearGradientBrush $hl, (Color '#FFFFFF' 70), (Color '#FFFFFF' 0), 90
        $g.FillRectangle($gl, $hl); $g.ResetClip()
    } elseif ($style -eq 'dark') { $keyColor = [Drawing.Color]::Black }
    if ($style -ne 'colored' -and $state -eq 'locked') { $keyColor = Color '#8A93A0' }
    $pen = New-Object Drawing.Pen $keyColor, (11 * $f)
    $pen.StartCap = 'Round'; $pen.EndCap = 'Round'; $pen.LineJoin = 'Round'
    $g.DrawEllipse($pen, 27 * $f, 29 * $f, 40 * $f, 40 * $f)
    $g.DrawLine($pen, 62 * $f, 64 * $f, 97 * $f, 99 * $f)
    $g.DrawLine($pen, 83 * $f, 85 * $f, 93 * $f, 75 * $f)
    $g.DrawLine($pen, 91 * $f, 93 * $f, 101 * $f, 83 * $f)
    $g.FillEllipse((New-Object Drawing.SolidBrush $keyColor), 42 * $f, 44 * $f, 10 * $f, 10 * $f)
    if ($state -eq 'cross' -or $state -eq 'bang') {
        $badge = if ($state -eq 'cross') { '#E5362B' } else { '#F59E0B' }
        $g.FillEllipse((New-Object Drawing.SolidBrush (Color '#FFFFFF')), 64 * $f, 64 * $f, 64 * $f, 64 * $f)
        $g.FillEllipse((New-Object Drawing.SolidBrush (Color $badge)), 68 * $f, 68 * $f, 56 * $f, 56 * $f)
        $wp = New-Object Drawing.Pen ([Drawing.Color]::White), (8 * $f); $wp.StartCap = 'Round'; $wp.EndCap = 'Round'
        if ($state -eq 'cross') {
            $g.DrawLine($wp, 86 * $f, 86 * $f, 106 * $f, 106 * $f); $g.DrawLine($wp, 106 * $f, 86 * $f, 86 * $f, 106 * $f)
        } else {
            $g.DrawLine($wp, 96 * $f, 80 * $f, 96 * $f, 98 * $f)
            $g.FillEllipse([Drawing.Brushes]::White, 91.5 * $f, 103 * $f, 9 * $f, 9 * $f)
        }
    }
    $g.Dispose(); $bmp.Save($file, [Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
}

function Save-Svg([string]$style, [string]$state, [string]$file) {
    $key = '#FFFFFF'; if ($style -eq 'dark') { $key = '#000000' }
    $top = '#5AAEFF'; $bot = '#0A64E8'
    if ($state -eq 'locked') { $top = '#A9B1BC'; $bot = '#5E6672'; if ($style -ne 'colored') { $key = '#8A93A0' } }
    $bg = ''
    if ($style -eq 'colored') {
        $bg = "<rect x=`"4`" y=`"4`" width=`"120`" height=`"120`" rx=`"28`" fill=`"url(#bg)`"/><rect x=`"4`" y=`"4`" width=`"120`" height=`"60`" rx=`"28`" fill=`"url(#gl)`"/>"
    }
    $badge = ''
    if ($state -eq 'cross') {
        $badge = '<circle cx="96" cy="96" r="32" fill="#FFFFFF"/><circle cx="96" cy="96" r="28" fill="#E5362B"/><path d="M86 86 L106 106 M106 86 L86 106" stroke="#FFFFFF" stroke-width="8" stroke-linecap="round"/>'
    } elseif ($state -eq 'bang') {
        $badge = '<circle cx="96" cy="96" r="32" fill="#FFFFFF"/><circle cx="96" cy="96" r="28" fill="#F59E0B"/><path d="M96 80 L96 98" stroke="#FFFFFF" stroke-width="8" stroke-linecap="round"/><circle cx="96" cy="107.5" r="4.5" fill="#FFFFFF"/>'
    }
    $svg = "<?xml version=`"1.0`" encoding=`"UTF-8`"?><svg xmlns=`"http://www.w3.org/2000/svg`" viewBox=`"0 0 128 128`"><defs><linearGradient id=`"bg`" x1=`"0`" y1=`"0`" x2=`"0`" y2=`"1`"><stop offset=`"0`" stop-color=`"$top`"/><stop offset=`"1`" stop-color=`"$bot`"/></linearGradient><linearGradient id=`"gl`" x1=`"0`" y1=`"0`" x2=`"0`" y2=`"1`"><stop offset=`"0`" stop-color=`"#FFFFFF`" stop-opacity=`".28`"/><stop offset=`".5`" stop-color=`"#FFFFFF`" stop-opacity=`"0`"/></linearGradient></defs>$bg<g fill=`"none`" stroke=`"$key`" stroke-width=`"11`" stroke-linecap=`"round`" stroke-linejoin=`"round`"><circle cx=`"47`" cy=`"49`" r=`"20`"/><path d=`"M62 64 L97 99 M83 85 L93 75 M91 93 L101 83`"/></g><circle cx=`"47`" cy=`"49`" r=`"5`" fill=`"$key`"/>$badge</svg>"
    [IO.File]::WriteAllText($file, $svg, (New-Object Text.UTF8Encoding $false))
}

# Icones de l'extension (manifeste, notifications, pages d'options) et icone de bascule du clavier
foreach ($s in 16, 18, 19, 32, 36, 38, 48, 64, 96, 128) {
    $n = "keepassxc_${s}x${s}.png"
    if (Test-Path (Join-Path $icons $n)) { Save-Png $s 'colored' 'normal' (Join-Path $icons $n) }
    $d = "keepassxc-dark_${s}x${s}.png"
    if (Test-Path (Join-Path $icons $d)) { Save-Png $s 'colored' 'normal' (Join-Path $icons $d) }
}
Save-Svg 'colored' 'normal' (Join-Path $icons 'keepassxc.svg')   # bannieres et notifications dans les pages

# Icones de la barre d'outils : 3 styles x etats (avec et sans "new_", identiques : pas de verification de mise a jour reseau)
foreach ($style in 'colored', 'dark', 'light') {
    foreach ($state in 'normal', 'locked', 'cross', 'bang', 'dark') {
        $st = if ($state -eq 'dark') { 'normal' } else { $state }
        foreach ($prefix in '', 'new_') {
            if ($state -eq 'dark' -and $prefix) { continue }
            $base = Join-Path $icons "toolbar\$style\icon_$prefix$state"
            Save-Png 64 $style $st "$base.png"
            Save-Svg $style $st "$base.svg"
        }
    }
}
Write-Host "Icones KEEGO ecrites dans $icons"
