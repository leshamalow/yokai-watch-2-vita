# Writes vita/src/language_names.inc: the few words of the console's own language screen (vita/src/languages.cpp), as pictures of their letters,
# since the port has no font. Drawn with DejaVu Sans, whose license allows it. Each is a width, a height, and runs from left to right and down:
# a byte's upper half is how many pixels less one, its lower half how much of each the letter covers, 0 to 15
#   powershell -File language_names.ps1 <language_names.inc>
param([Parameter(Mandatory = $true)][string]$To)
Add-Type -AssemblyName System.Drawing
$ErrorActionPreference = 'Stop'
# whatever is outside of ASCII is written by its number, so that this file may be read in any encoding
function U([string]$s) { [regex]::Replace($s, '\{([0-9A-F]{4})\}', { param($m) [string][char][Convert]::ToInt32($m.Groups[1].Value, 16) }) }
$words = [ordered]@{
    NAMES = @('English', (U 'Fran{00E7}ais'), 'Deutsch', (U 'Espa{00F1}ol'), 'Italiano', 'Nederlands', (U '{0420}{0443}{0441}{0441}{043A}{0438}{0439}'))
    TITLES = @('Choose your language', (U 'Choisis ta langue'), (U 'W{00E4}hle deine Sprache'), 'Elige tu idioma', 'Scegli la tua lingua', 'Kies je taal', (U '{0412}{044B}{0431}{0435}{0440}{0438} {044F}{0437}{044B}{043A}'))
    HINTS = @('To choose again: hold SELECT while the game starts', (U 'Pour changer : maintiens SELECT au lancement du jeu'), (U 'Neu w{00E4}hlen: beim Start SELECT gedr{00FC}ckt halten'),
        (U 'Para cambiar: mant{00E9}n SELECT al iniciar el juego'), (U "Per cambiare: tieni premuto SELECT all'avvio"), 'Opnieuw kiezen: houd SELECT ingedrukt bij het opstarten',
        (U '{0427}{0442}{043E}{0431}{044B} {0441}{043C}{0435}{043D}{0438}{0442}{044C}: {0443}{0434}{0435}{0440}{0436}{0438}{0432}{0430}{0439} SELECT {043F}{0440}{0438} {0437}{0430}{043F}{0443}{0441}{043A}{0435}'))
}
$sizes = @{ NAMES = 27; TITLES = 33; HINTS = 19 }
$out = New-Object System.Text.StringBuilder
[void]$out.AppendLine('// Made by vita/tools/language_names.ps1: not to be changed by hand')
foreach ($kind in $words.Keys) {
    $style = if ($kind -eq 'HINTS') { [System.Drawing.FontStyle]::Regular } else { [System.Drawing.FontStyle]::Bold }
    $font = New-Object System.Drawing.Font 'DejaVu Sans', $sizes[$kind], $style, ([System.Drawing.GraphicsUnit]::Pixel)
    if ($font.Name -ne 'DejaVu Sans') { throw 'DejaVu Sans is not installed' }
    $i = 0
    foreach ($word in $words[$kind]) {
        $b = New-Object System.Drawing.Bitmap 900, 60, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
        $g = [System.Drawing.Graphics]::FromImage($b)
        $g.TextRenderingHint = 'AntiAlias'; $g.Clear([System.Drawing.Color]::Black)
        $g.DrawString($word, $font, [System.Drawing.Brushes]::White, 4, 4, [System.Drawing.StringFormat]::GenericTypographic)
        $right = [int][Math]::Ceiling($g.MeasureString($word, $font, 900, [System.Drawing.StringFormat]::GenericTypographic).Width) + 6
        $high = [int]($sizes[$kind] * 1.3) + 4 # the same for all of a kind: their lines stay level
        $runs = New-Object System.Collections.Generic.List[string]
        $value = -1; $n = 0
        for ($y = 0; $y -lt $high; $y++) {
            for ($x = 2; $x -lt $right; $x++) {
                $v = [int][Math]::Round($b.GetPixel($x, $y + 2).G / 17)
                if ($v -eq $value -and $n -lt 16) { $n++ } else { if ($n) { $runs.Add([string](($n - 1) * 16 + $value)) }; $value = $v; $n = 1 }
            }
        }
        $runs.Add([string](($n - 1) * 16 + $value))
        [void]$out.AppendLine("static const uint8_t ${kind}_$i[] = {")
        for ($k = 0; $k -lt $runs.Count; $k += 60) { [void]$out.AppendLine('    ' + ($runs.GetRange($k, [Math]::Min(60, $runs.Count - $k)) -join ',') + ',') }
        [void]$out.AppendLine('};')
        $words[$kind][$i] = "{$($right - 2), $high, ${kind}_$i, sizeof ${kind}_$i}"
        $i++
    }
    [void]$out.AppendLine("static const Word $kind[] = {$($words[$kind] -join ', ')};")
}
[System.IO.File]::WriteAllText($To, $out.ToString().Replace("`r`n", "`n"))
