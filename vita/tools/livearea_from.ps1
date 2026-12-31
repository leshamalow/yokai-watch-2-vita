# The pictures of the console's home screen from one picture of the player's own, square or nearly: icon0, pic0, bg0 and startup, as 24-bit PNGs.
# indexed_png.py then gives them the 256 colors the console wants, and -DCLOCKWORK_ART=<that folder> puts them into the VPK in the place of
# vita/sce_sys. Such pictures are somebody's: they stay out of the repository.
#   powershell -File livearea_from.ps1 <picture> <folder> [-Edge <n>] [-Title x,y,w,h]
# Edge: how much of each side to leave out, in thousandths (a frame, round corners). Title: what of it goes on the way in, in thousandths too
param([Parameter(Mandatory = $true)][string]$Picture, [Parameter(Mandatory = $true)][string]$Folder, [int]$Edge = 22, [double[]]$Title = @(30, 40, 440, 262))
Add-Type -AssemblyName System.Drawing, PresentationCore, WindowsBase
$ErrorActionPreference = 'Stop'

# whatever Windows can read, WebP too
$stream = [System.IO.File]::OpenRead($Picture)
$frame = [System.Windows.Media.Imaging.BitmapDecoder]::Create($stream, 'PreservePixelFormat', 'OnLoad').Frames[0]
$plain = New-Object System.Windows.Media.Imaging.FormatConvertedBitmap $frame, ([System.Windows.Media.PixelFormats]::Bgra32), $null, 0
$png = New-Object System.Windows.Media.Imaging.PngBitmapEncoder
$png.Frames.Add([System.Windows.Media.Imaging.BitmapFrame]::Create($plain))
$memory = New-Object System.IO.MemoryStream
$png.Save($memory); $stream.Close()
$source = New-Object System.Drawing.Bitmap $memory
$W = $source.Width; $H = $source.Height
Write-Output "picture: $W by $H"

function New-Picture([int]$w, [int]$h) {
    $b = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [System.Drawing.Graphics]::FromImage($b)
    $g.SmoothingMode = 'AntiAlias'; $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'
    @{ Image = $b; G = $g; W = $w; H = $h }
}
function Add-Part($p, [double[]]$from, [double[]]$to) { # both x, y, w, h; from: in thousandths
    $s = New-Object System.Drawing.RectangleF ($from[0] * $W / 1000), ($from[1] * $H / 1000), ($from[2] * $W / 1000), ($from[3] * $H / 1000)
    $d = New-Object System.Drawing.RectangleF $to[0], $to[1], $to[2], $to[3]
    $p.G.DrawImage($source, $d, $s, [System.Drawing.GraphicsUnit]::Pixel)
}
# out of focus and darker, to lie behind: down to a few pixels and up again
function Add-Ground($p, [int]$shade) {
    $small = New-Picture 24 14
    Add-Part $small @(120, 330, 760, 443) @(0, 0, 24, 14)
    $middle = New-Picture 120 70
    $middle.G.DrawImage($small.Image, (New-Object System.Drawing.Rectangle -4, -4, 128, 78))
    $p.G.DrawImage($middle.Image, (New-Object System.Drawing.Rectangle -10, -10, ($p.W + 20), ($p.H + 20)))
    $p.G.FillRectangle((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb($shade, 14, 12, 34))), 0, 0, $p.W, $p.H)
}
function Get-Round([single]$x, [single]$y, [single]$w, [single]$h, [single]$r) {
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddArc($x, $y, 2 * $r, 2 * $r, 180, 90); $path.AddArc($x + $w - 2 * $r, $y, 2 * $r, 2 * $r, 270, 90)
    $path.AddArc($x + $w - 2 * $r, $y + $h - 2 * $r, 2 * $r, 2 * $r, 0, 90); $path.AddArc($x, $y + $h - 2 * $r, 2 * $r, 2 * $r, 90, 90)
    $path.CloseFigure(); $path
}
function Add-Card($p, [single]$x, [single]$y, [single]$side, [single]$r, [bool]$line) { # all of the picture, on what is behind
    if ($line) { foreach ($i in 1..8) { $p.G.FillPath((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(16, 0, 0, 0))), (Get-Round ($x - 2 * $i) ($y - 2 * $i + 4) ($side + 4 * $i) ($side + 4 * $i) ($r + 2 * $i))) } }
    $path = Get-Round $x $y $side $side $r
    $p.G.SetClip($path)
    Add-Part $p @($Edge, $Edge, (1000 - 2 * $Edge), (1000 - 2 * $Edge)) @($x, $y, $side, $side)
    $p.G.ResetClip()
    if ($line) { $p.G.DrawPath((New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(150, 255, 255, 255)), 2), $path) }
}
function Save-Picture($p, [string]$name) { $p.Image.Save((Join-Path $Folder $name), [System.Drawing.Imaging.ImageFormat]::Png) }

New-Item -ItemType Directory -Force $Folder | Out-Null
$icon = New-Picture 128 128 # the console cuts a round shape out of it: the corners are never seen
Add-Ground $icon 0; Add-Card $icon 0 0 128 14 $false; Save-Picture $icon 'icon0.png'
$start = New-Picture 960 544 # while it starts: whole, in the middle
Add-Ground $start 110; Add-Card $start 224 16 512 46 $true; Save-Picture $start 'pic0.png'
$ground = New-Picture 840 500 # behind the way in, which covers its middle: the title above, those two below
$high = 1000 - 2 * $Edge; $part = $high * 500 / 840 * $W / $H
Add-Ground $ground 60; $ground.G.SetClip((Get-Round -2 -2 844 700 76)) # its round corners show what is behind
Add-Part $ground @($Edge, $Edge, $high, $part) @(0, 0, 840, 500); $ground.G.ResetClip(); Save-Picture $ground 'bg0.png'
$gate = New-Picture 280 158
Add-Part $gate $Title @(0, 0, 280, 158); Save-Picture $gate 'startup.png'
