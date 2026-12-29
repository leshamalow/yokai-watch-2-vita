# Draws the pictures of the console's home screen (vita/sce_sys): a town at dusk, and a glass that shows what hides there. Nothing in them comes
# from the game. They are drawn in full color here; indexed_png.py then gives them the 256 colors the console wants.
#   powershell -File livearea.ps1 <folder>        icon0, pic0, bg0 and startup, as 24-bit PNGs
param([Parameter(Mandatory = $true)][string]$Folder)
Add-Type -AssemblyName System.Drawing
$ErrorActionPreference = 'Stop'

function Get-Color([string]$hex, [int]$alpha = 255) { $c = [System.Drawing.ColorTranslator]::FromHtml($hex); [System.Drawing.Color]::FromArgb($alpha, $c.R, $c.G, $c.B) }
function New-Picture([int]$w, [int]$h) {
    $b = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [System.Drawing.Graphics]::FromImage($b)
    $g.SmoothingMode = 'AntiAlias'; $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'; $g.TextRenderingHint = 'AntiAlias'
    @{ Image = $b; G = $g; W = $w; H = $h }
}
function Add-Glow($g, [single]$x, [single]$y, [single]$r, [string]$hex, [int]$alpha) {
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddEllipse($x - $r, $y - $r, 2 * $r, 2 * $r)
    $brush = New-Object System.Drawing.Drawing2D.PathGradientBrush $path
    $brush.CenterColor = Get-Color $hex $alpha
    $brush.SurroundColors = @((Get-Color $hex 0))
    $g.FillPath($brush, $path)
}
function Add-Sky($p) {
    $rect = New-Object System.Drawing.Rectangle 0, 0, $p.W, $p.H
    $brush = New-Object System.Drawing.Drawing2D.LinearGradientBrush $rect, ([System.Drawing.Color]::Black), ([System.Drawing.Color]::White), 90
    $blend = New-Object System.Drawing.Drawing2D.ColorBlend 5
    $blend.Colors = @((Get-Color '#14163f'), (Get-Color '#2b2167'), (Get-Color '#6a2f86'), (Get-Color '#d9577a'), (Get-Color '#ffb067'))
    $blend.Positions = @(0.0, 0.32, 0.6, 0.84, 1.0)
    $brush.InterpolationColors = $blend
    $p.G.FillRectangle($brush, $rect)
}
function Add-Stars($p, [int]$count, [double]$scale, [int]$seed) {
    $random = New-Object System.Random $seed
    for ($i = 0; $i -lt $count; $i++) {
        $x = $random.NextDouble() * $p.W; $y = $random.NextDouble() * $p.H * 0.5; $r = (0.6 + 1.1 * $random.NextDouble()) * $scale
        $p.G.FillEllipse((New-Object System.Drawing.SolidBrush (Get-Color '#fff6dc' (90 + $random.Next(150)))), [single]($x - $r), [single]($y - $r), [single](2 * $r), [single](2 * $r))
    }
}
function Add-Moon($p, [single]$x, [single]$y, [single]$r) {
    Add-Glow $p.G $x $y ($r * 2.6) '#ffe3a8' 110
    $p.G.FillEllipse((New-Object System.Drawing.SolidBrush (Get-Color '#ffedc4')), ($x - $r), ($y - $r), (2 * $r), (2 * $r))
    foreach ($c in @(@(-0.35, -0.2, 0.2), @(0.25, 0.3, 0.26), @(0.3, -0.4, 0.12), @(-0.2, 0.45, 0.11))) {
        $k = $c[2] * $r
        $p.G.FillEllipse((New-Object System.Drawing.SolidBrush (Get-Color '#f3d59a' 150)), [single]($x + $c[0] * $r - $k), [single]($y + $c[1] * $r - $k), [single](2 * $k), [single](2 * $k))
    }
}
function Add-Hills($p, [single]$base, [single]$high, [string]$hex, [double]$phase) {
    $points = New-Object 'System.Collections.Generic.List[System.Drawing.PointF]'
    $points.Add((New-Object System.Drawing.PointF 0, $p.H))
    for ($x = 0; $x -le $p.W; $x += [Math]::Max(2, $p.W / 120)) {
        $t = $x / $p.W * 6.283
        $points.Add((New-Object System.Drawing.PointF ([single]$x), ([single]($base - $high * (0.55 + 0.3 * [Math]::Sin($t * 1.1 + $phase) + 0.15 * [Math]::Sin($t * 2.7 + $phase * 2))))))
    }
    $points.Add((New-Object System.Drawing.PointF $p.W, $p.H))
    $p.G.FillPolygon((New-Object System.Drawing.SolidBrush (Get-Color $hex)), $points.ToArray())
}
# houses with their roofs' ends turned up a little, some windows lit, and poles with their wires
function Add-Town($p, [single]$ground, [single]$size, [string]$hex, [int]$seed, [double]$lit) {
    $random = New-Object System.Random $seed
    $dark = New-Object System.Drawing.SolidBrush (Get-Color $hex)
    $window = New-Object System.Drawing.SolidBrush (Get-Color '#ffd36b')
    $x = - $size * 0.3
    while ($x -lt $p.W) {
        $w = $size * (0.8 + 0.8 * $random.NextDouble()); $h = $size * (0.5 + 0.75 * $random.NextDouble()); $top = $ground - $h; $over = $size * 0.13; $roof = $size * (0.25 + 0.2 * $random.NextDouble())
        $p.G.FillRectangle($dark, [single]$x, [single]$top, [single]$w, [single]($p.H - $top))
        $path = New-Object System.Drawing.Drawing2D.GraphicsPath
        $path.AddBezier([single]($x - $over), [single]($top - $size * 0.03), [single]($x + $w * 0.12), [single]$top, [single]($x + $w * 0.25), [single]($top - $roof * 0.7), [single]($x + $w * 0.32), [single]($top - $roof))
        $path.AddLine([single]($x + $w * 0.32), [single]($top - $roof), [single]($x + $w * 0.68), [single]($top - $roof))
        $path.AddBezier([single]($x + $w * 0.68), [single]($top - $roof), [single]($x + $w * 0.75), [single]($top - $roof * 0.7), [single]($x + $w * 0.88), [single]$top, [single]($x + $w + $over), [single]($top - $size * 0.03))
        $path.AddLine([single]($x + $w + $over), [single]($top + $size * 0.05), [single]($x - $over), [single]($top + $size * 0.05))
        $p.G.FillPath($dark, $path)
        $s = $size * 0.13
        for ($a = $x + $s; $a + $s -lt $x + $w; $a += $s * 1.9) {
            for ($b = $top + $s * 1.1; $b + $s -lt $ground + $size * 0.3; $b += $s * 2.1) {
                if ($random.NextDouble() -lt $lit) { $p.G.FillRectangle($window, [single]$a, [single]$b, [single]$s, [single]($s * 1.05)) }
            }
        }
        $x += $w + $size * (0.1 + 0.35 * $random.NextDouble())
    }
}
function Add-Wires($p, [single]$ground, [single]$high, [string]$hex, [double[]]$places) {
    $pen = New-Object System.Drawing.Pen (Get-Color $hex), ([single]($high * 0.035)); $thin = New-Object System.Drawing.Pen (Get-Color $hex), ([single]([Math]::Max(1, $high * 0.009)))
    $before = $null
    foreach ($share in $places) {
        $x = [single]($share * $p.W); $top = [single]($ground - $high); $arm = [single]($high * 0.17)
        $p.G.DrawLine($pen, $x, $p.H, $x, $top)
        foreach ($k in 0.05, 0.16) { $p.G.DrawLine($pen, [single]($x - $arm), [single]($top + $high * $k), [single]($x + $arm), [single]($top + $high * $k)) }
        if ($null -ne $before) {
            foreach ($k in 0.05, 0.16) { foreach ($side in -1, 1) {
                $x0 = [single]($before + $side * $arm); $x1 = [single]($x + $side * $arm); $y = [single]($top + $high * $k); $low = [single]($y + $high * 0.16)
                $p.G.DrawBezier($thin, $x0, $y, [single]($x0 + ($x1 - $x0) * 0.33), $low, [single]($x0 + ($x1 - $x0) * 0.67), $low, $x1, $y)
            } }
        }
        $before = $x
    }
}
# a small ghostly flame that looks about. `lean`: which way its tip goes
function Add-Wisp($g, [single]$x, [single]$y, [single]$r, [string]$body, [string]$light, [double]$lean, [int]$alpha = 255) {
    Add-Glow $g $x $y ([single]($r * 2.1)) $body ([int](120 * $alpha / 255))
    $tip = $x + $lean * $r
    $flame = {
        param([double]$k)
        $path = New-Object System.Drawing.Drawing2D.GraphicsPath
        $q = $r * $k; $cy = $y + $r * 0.12 * (1 - $k)
        $path.AddBezier([single]$tip, [single]($cy - 1.75 * $q), [single]($x + 0.25 * $q + $lean * $q * 0.4), [single]($cy - 1.05 * $q), [single]($x + $q), [single]($cy - 0.75 * $q), [single]($x + $q), [single]($cy + 0.05 * $q))
        $path.AddBezier([single]($x + $q), [single]($cy + 0.05 * $q), [single]($x + $q), [single]($cy + 1.15 * $q), [single]($x - $q), [single]($cy + 1.15 * $q), [single]($x - $q), [single]($cy + 0.05 * $q))
        $path.AddBezier([single]($x - $q), [single]($cy + 0.05 * $q), [single]($x - $q), [single]($cy - 0.65 * $q), [single]($x - 0.35 * $q + $lean * $q * 0.2), [single]($cy - 0.8 * $q), [single]$tip, [single]($cy - 1.75 * $q))
        $path
    }
    $g.FillPath((New-Object System.Drawing.SolidBrush (Get-Color $body $alpha)), (& $flame 1.0))
    $g.FillPath((New-Object System.Drawing.SolidBrush (Get-Color $light $alpha)), (& $flame 0.7))
    $eye = New-Object System.Drawing.SolidBrush (Get-Color '#1b1740' $alpha); $shine = New-Object System.Drawing.SolidBrush (Get-Color '#ffffff' $alpha)
    foreach ($side in -1, 1) {
        $ex = $x + $side * 0.32 * $r; $ey = $y + 0.05 * $r
        $g.FillEllipse($eye, [single]($ex - 0.13 * $r), [single]($ey - 0.19 * $r), [single](0.26 * $r), [single](0.38 * $r))
        $g.FillEllipse($shine, [single]($ex - 0.02 * $r), [single]($ey - 0.13 * $r), [single](0.1 * $r), [single](0.12 * $r))
    }
    $mouth = New-Object System.Drawing.Pen (Get-Color '#1b1740' $alpha), ([single]($r * 0.07)); $mouth.StartCap = 'Round'; $mouth.EndCap = 'Round'
    $g.DrawArc($mouth, [single]($x - 0.16 * $r), [single]($y + 0.2 * $r), [single](0.32 * $r), [single](0.24 * $r), 15, 150)
}
# the glass: a brass ring with a handle, and what is hidden in it
function Add-Glass($g, [single]$x, [single]$y, [single]$r, [double]$angle) {
    $state = $g.Save()
    $g.TranslateTransform($x, $y); $g.RotateTransform([single]$angle)
    $grip = New-Object System.Drawing.Pen (Get-Color '#3a2354'), ([single]($r * 0.34)); $grip.EndCap = 'Round'; $grip.StartCap = 'Round'
    $g.DrawLine($grip, [single]($r * 1.42), 0, [single]($r * 2.15), 0)
    $gripLight = New-Object System.Drawing.Pen (Get-Color '#7a4aa0'), ([single]($r * 0.12)); $gripLight.EndCap = 'Round'; $gripLight.StartCap = 'Round'
    $g.DrawLine($gripLight, [single]($r * 1.46), [single](-$r * 0.05), [single]($r * 2.08), [single](-$r * 0.05))
    $neck = New-Object System.Drawing.Pen (Get-Color '#e9a93c'), ([single]($r * 0.2))
    $g.DrawLine($neck, [single]($r * 1.05), 0, [single]($r * 1.36), 0)
    $g.Restore($state)
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddEllipse($x - $r, $y - $r, 2 * $r, 2 * $r)
    $fill = New-Object System.Drawing.Drawing2D.PathGradientBrush $path
    $fill.CenterColor = Get-Color '#1f7f8f'; $fill.SurroundColors = @((Get-Color '#0b2a4a'))
    $g.FillPath($fill, $path)
    $state = $g.Save(); $g.SetClip($path)
    foreach ($k in 0.55, 0.8) { $g.DrawEllipse((New-Object System.Drawing.Pen (Get-Color '#7fe9e0' 45), ([single]($r * 0.02))), [single]($x - $k * $r), [single]($y - $k * $r), [single](2 * $k * $r), [single](2 * $k * $r)) }
    Add-Wisp $g $x ([single]($y + $r * 0.18)) ([single]($r * 0.46)) '#39c7c0' '#b9fff0' 0.25
    $g.FillPie((New-Object System.Drawing.SolidBrush (Get-Color '#ffffff' 34)), [single]($x - $r * 0.92), [single]($y - $r * 0.92), [single](1.84 * $r), [single](1.84 * $r), 190, 75)
    $g.Restore($state)
    $dark = New-Object System.Drawing.Pen (Get-Color '#7a4a12'), ([single]($r * 0.25)); $brass = New-Object System.Drawing.Pen (Get-Color '#f0b445'), ([single]($r * 0.17)); $bright = New-Object System.Drawing.Pen (Get-Color '#fff0b8'), ([single]($r * 0.045))
    $g.DrawEllipse($dark, ($x - $r), ($y - $r), (2 * $r), (2 * $r)); $g.DrawEllipse($brass, ($x - $r), ($y - $r), (2 * $r), (2 * $r))
    $g.DrawArc($bright, [single]($x - $r * 1.03), [single]($y - $r * 1.03), [single](2.06 * $r), [single](2.06 * $r), 195, 85)
}
function Add-Words($g, [string]$words, [string]$font, [single]$size, [single]$x, [single]$y, [string]$top, [string]$low, [string]$edge, [single]$line, [single]$slant = 0) {
    # centered on x, y
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddString($words, (New-Object System.Drawing.FontFamily $font), 0, $size, (New-Object System.Drawing.PointF 0, 0), ([System.Drawing.StringFormat]::GenericTypographic))
    $box = $path.GetBounds()
    $m = New-Object System.Drawing.Drawing2D.Matrix 1, 0, $slant, 1, 0, 0
    $m.Translate([single](- $box.X - $box.Width / 2), [single](- $box.Y - $box.Height / 2))
    $path.Transform($m)
    $m = New-Object System.Drawing.Drawing2D.Matrix; $m.Translate($x, $y); $path.Transform($m)
    if ($line -gt 0) {
        $shadow = $path.Clone(); $m = New-Object System.Drawing.Drawing2D.Matrix; $m.Translate([single]($line * 0.35), [single]($line * 0.75)); $shadow.Transform($m)
        foreach ($pass in @(@($shadow, '#0a0824', 150), @($path, $edge, 255))) {
            $pen = New-Object System.Drawing.Pen (Get-Color $pass[1] $pass[2]), $line; $pen.LineJoin = 'Round'
            $g.DrawPath($pen, $pass[0])
        }
    }
    $box = $path.GetBounds()
    $brush = New-Object System.Drawing.Drawing2D.LinearGradientBrush (New-Object System.Drawing.RectangleF $box.X, ($box.Y - 1), $box.Width, ($box.Height + 2)), (Get-Color $top), (Get-Color $low), 90
    $g.FillPath($brush, $path)
}
function Add-Title($g, [single]$x, [single]$y, [single]$size) {
    Add-Words $g 'YO-KAI' 'Segoe UI Black' $size ([single]($x - $size * 0.62)) ([single]($y - $size * 0.46)) '#fffbe0' '#ffc93d' '#5a1d6b' ([single]($size * 0.17)) -0.12
    Add-Words $g 'WATCH' 'Segoe UI Black' $size ([single]($x - $size * 0.42)) ([single]($y + $size * 0.46)) '#ffffff' '#8ff0e6' '#17346b' ([single]($size * 0.17)) -0.12
    Add-Words $g '2' 'Segoe UI Black' ([single]($size * 2.05)) ([single]($x + $size * 2.24)) $y '#ffe27a' '#ff6a4d' '#5a1d6b' ([single]($size * 0.2)) -0.12
}
function Save-Picture($p, [string]$name) { $p.G.Dispose(); $p.Image.Save((Join-Path $Folder $name), [System.Drawing.Imaging.ImageFormat]::Png); $p.Image.Dispose() }

# the launch picture: stays until the game draws its first one
$p = New-Picture 960 544
Add-Sky $p; Add-Stars $p 90 1.0 3; Add-Moon $p 640 84 44
Add-Hills $p 430 130 '#4a2571' 0.6; Add-Hills $p 470 90 '#35195c' 2.4
Add-Town $p 500 88 '#1f1145' 11 0.33; Add-Wires $p 520 215 '#140b33' @(-0.04, 0.27, 0.6, 1.05); Add-Town $p 552 66 '#140b33' 5 0.22
Add-Glass $p.G 768 268 104 48
Add-Wisp $p.G 588 402 25 '#ff7aa8' '#ffd6e4' -0.35 235; Add-Wisp $p.G 902 96 21 '#8d7bff' '#dcd6ff' 0.4 235; Add-Wisp $p.G 56 384 19 '#39c7c0' '#b9fff0' 0.3 215
Add-Title $p.G 292 232 102
Add-Words $p.G ('Chargement' + [char]0x2026) 'Segoe UI Semibold' 21 868 518 '#ffffff' '#d8d0ff' '#140b33' 4
Save-Picture $p 'pic0.png'

# behind the page of the home screen: quiet in the middle and on the right, where the console puts the button
$p = New-Picture 840 500
Add-Sky $p; Add-Stars $p 80 1.0 8; Add-Moon $p 742 82 40
Add-Hills $p 400 120 '#4a2571' 1.9; Add-Hills $p 440 85 '#35195c' 0.2
Add-Town $p 470 80 '#1f1145' 21 0.3; Add-Wires $p 480 185 '#140b33' @(0.06, 0.45, 0.97); Add-Town $p 512 60 '#140b33' 9 0.2
Add-Wisp $p.G 78 300 24 '#39c7c0' '#b9fff0' 0.3 235; Add-Wisp $p.G 205 350 16 '#ff7aa8' '#ffd6e4' -0.3 220
Add-Title $p.G 214 104 66
Save-Picture $p 'bg0.png'

# the button
$p = New-Picture 280 158
Add-Sky $p; Add-Stars $p 26 0.9 4; Add-Hills $p 150 46 '#35195c' 1.1; Add-Town $p 158 30 '#140b33' 7 0.3
Add-Glass $p.G 74 66 40 52
Add-Words $p.G ('D' + [char]0xE9 + 'marrer') 'Segoe UI Black' 33 186 70 '#fffbe0' '#ffc93d' '#5a1d6b' 7 -0.08
$p.G.DrawRectangle((New-Object System.Drawing.Pen (Get-Color '#f0b445'), 5), 2, 2, 275, 153)
Save-Picture $p 'startup.png'

# the bubble: the console cuts it round
$p = New-Picture 128 128
Add-Sky $p; Add-Stars $p 14 0.8 6; Add-Hills $p 118 34 '#35195c' 0.4; Add-Town $p 124 24 '#140b33' 3 0.3
Add-Glass $p.G 58 54 35 50
Add-Words $p.G '2' 'Segoe UI Black' 46 97 34 '#ffe27a' '#ff6a4d' '#5a1d6b' 8 -0.1
Save-Picture $p 'icon0.png'
