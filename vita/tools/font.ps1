# Writes vita/src/font.inc: the letters of the port's own screens (vita/src/text.cpp). Drawn with DejaVu Sans, whose license allows it. For each
# letter its number, its width with the space after it, and the picture's width; then runs from left to right and down: a byte's upper half is how
# many pixels less one, its lower half how much of each the letter covers, 0 to 15
#   powershell -File font.ps1 <font.inc>
param([Parameter(Mandatory = $true)][string]$To)
Add-Type -AssemblyName System.Drawing
$ErrorActionPreference = 'Stop'
$letters = New-Object System.Collections.Generic.List[int]
foreach ($i in 32..126) { $letters.Add($i) }
foreach ($i in 0xA1, 0xA9, 0xAB, 0xB7, 0xBB, 0xBF) { $letters.Add($i) }
foreach ($i in 0xC0..0xFF) { if ($i -ne 0xD7 -and $i -ne 0xF7) { $letters.Add($i) } }
foreach ($i in 0x152, 0x153, 0x401, 0x451) { $letters.Add($i) }
foreach ($i in 0x410..0x44F) { $letters.Add($i) }
foreach ($i in 0x2019, 0x2026, 0x2192) { $letters.Add($i) }
$letters.Sort()
$out = New-Object System.Text.StringBuilder
[void]$out.AppendLine('// Made by vita/tools/font.ps1: not to be changed by hand')
$plain = [System.Drawing.StringFormat]::GenericTypographic.Clone()
$plain.FormatFlags = $plain.FormatFlags -bor [System.Drawing.StringFormatFlags]::MeasureTrailingSpaces
foreach ($face in @(@('BIG', 26, 'Bold'), @('SMALL', 20, 'Regular'))) {
    $name, $size, $style = $face
    $font = New-Object System.Drawing.Font 'DejaVu Sans', $size, ([System.Drawing.FontStyle]$style), ([System.Drawing.GraphicsUnit]::Pixel)
    if ($font.Name -ne 'DejaVu Sans') { throw 'DejaVu Sans is not installed' }
    $high = [int][Math]::Ceiling($size * 1.3)
    $runs = New-Object System.Collections.Generic.List[string]
    $rows = New-Object System.Collections.Generic.List[string]
    $b = New-Object System.Drawing.Bitmap 64, 64, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [System.Drawing.Graphics]::FromImage($b)
    $g.TextRenderingHint = 'AntiAlias'
    foreach ($letter in $letters) {
        $s = [string][char]$letter
        $step = $g.MeasureString($s, $font, 900, $plain).Width
        $g.Clear([System.Drawing.Color]::Black)
        $g.DrawString($s, $font, [System.Drawing.Brushes]::White, 6, 2, $plain)
        $wide = [int][Math]::Ceiling($step) + 6 # three more on each side, where some letters reach
        $at = $runs.Count
        $value = -1; $n = 0
        for ($y = 0; $y -lt $high; $y++) {
            for ($x = 3; $x -lt 3 + $wide; $x++) {
                $v = [int][Math]::Round($b.GetPixel($x, $y + 2).G / 17)
                if ($v -eq $value -and $n -lt 16) { $n++ } else { if ($n) { $runs.Add([string](($n - 1) * 16 + $value)) }; $value = $v; $n = 1 }
            }
        }
        $runs.Add([string](($n - 1) * 16 + $value))
        $rows.Add(('{{{0},{1},{2},{3}}}' -f $letter, [int][Math]::Round($step * 16), $wide, $at))
    }
    [void]$out.AppendLine("static const uint8_t ${name}_RUNS[] = {")
    for ($k = 0; $k -lt $runs.Count; $k += 60) { [void]$out.AppendLine('    ' + ($runs.GetRange($k, [Math]::Min(60, $runs.Count - $k)) -join ',') + ',') }
    [void]$out.AppendLine('};')
    [void]$out.AppendLine("static const Letter ${name}_LETTERS[] = {")
    for ($k = 0; $k -lt $rows.Count; $k += 12) { [void]$out.AppendLine('    ' + ($rows.GetRange($k, [Math]::Min(12, $rows.Count - $k)) -join ', ') + ',') }
    [void]$out.AppendLine('};')
    [void]$out.AppendLine("constexpr int ${name}_HIGH = $high;")
}
[System.IO.File]::WriteAllText($To, $out.ToString().Replace("`r`n", "`n"))
