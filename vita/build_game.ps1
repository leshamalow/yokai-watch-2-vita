<#
.SYNOPSIS
Makes what the PS Vita needs, from your own decrypted dump: the application (.vpk), which holds nothing of the game and is the same for every
version of it, and the code of your version (.suprx), which goes beside the dump on the console. Run it yourself: nothing is downloaded or
uploaded, and the dump is only read.

.EXAMPLE
.\build_game.ps1 -Dump "D:\dumps\game.3ds" -VitaSdk "C:\vitasdk"

.EXAMPLE
.\build_game.ps1 -Dump "D:\dumps\bony.3ds" -Also "D:\dumps\fleshy.3ds" -VitaSdk "C:\vitasdk"
Bony Spirits and Fleshy Souls of one region share their code: a file for both, for those who have both.

.EXAMPLE
.\build_game.ps1 -ApplicationOnly -VitaSdk "C:\vitasdk"
The .vpk alone, in a minute or two and without a dump: the one that may be given to others.

.NOTES
Everything made from the dump (its code, the C translated from it, the .suprx) goes in -Work, outside
the repository. It is derived from the game: keep it to yourself.
#>
param(
    [string]$Dump = '',                                   # .3ds / .cci / .cxi / .cia, decrypted
    [string]$Also = '',                                   # the dump of the other version that shares its code, if you have it
    [switch]$ApplicationOnly,                             # no dump: the .vpk alone
    [string]$Work = (Join-Path $HOME 'clockwork-build'),  # keep it short: Windows limits path lengths
    [string]$VitaSdk = $env:VITASDK,
    [string]$ToolsPath = '',                              # a folder with cmake and ninja, if not in PATH
    [string]$Game = '',                                   # default: found from the dump's program id
    [string]$Art = '',                                    # pictures of your own for the home screen, in a second .vpk: see tools/livearea_from.ps1
    [string]$Programs = '',                               # programs for the GPU to compile in advance: see tools/pack_programs.py
    [string]$Order = '',                                  # which functions to put together: see tools/function_order.py
    [int]$Jobs = [Math]::Max(1, [int]([Environment]::ProcessorCount / 2)) # the generated C takes a lot of memory to compile
)
$ErrorActionPreference = 'Stop'
$vita = $PSScriptRoot
$repo = Split-Path $vita -Parent

function Invoke-Step([string]$What, [string]$Exe, [string[]]$Arguments) {
    Write-Host "== $What"
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$What failed (exit code $LASTEXITCODE)" }
}

if (-not $ApplicationOnly) {
    if (-not $Dump -or -not (Test-Path -LiteralPath $Dump -PathType Leaf)) { throw "No such dump: $Dump (or -ApplicationOnly, for the .vpk alone)" }
    $Dump = (Resolve-Path -LiteralPath $Dump).ProviderPath
    if ($Also) { $Also = (Resolve-Path -LiteralPath $Also).ProviderPath }
}
if (-not $VitaSdk -or -not (Test-Path (Join-Path $VitaSdk 'share\vita.toolchain.cmake'))) { throw 'VitaSDK not found: pass -VitaSdk <folder>' }
$env:VITASDK = $VitaSdk -replace '\\', '/'
$env:PATH = "$(Join-Path $VitaSdk 'bin');$ToolsPath;$env:PATH"
foreach ($tool in @('cmake', 'ninja') + $(if (-not $ApplicationOnly) { 'cargo' })) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) { throw "$tool not found (add it to PATH, or pass -ToolsPath)" }
}
New-Item -ItemType Directory -Force $Work | Out-Null
$Work = (Resolve-Path -LiteralPath $Work).ProviderPath

$dumpOptions = @()
if (-not $ApplicationOnly) {
    $env:CARGO_TARGET_DIR = Join-Path $Work 'tools'
    Invoke-Step 'Building the recompiler' 'cargo' @('build', '--release', '--quiet', '--manifest-path', (Join-Path $repo 'Cargo.toml'))
    $bin = Join-Path $env:CARGO_TARGET_DIR 'release'

    # each dump's code, and which version it is
    $extracted = @()
    $programs = @()
    foreach ($one in @($Dump) + $(if ($Also) { $Also })) {
        $to = Join-Path $Work $(if ($extracted) { 'extracted-also' } else { 'extracted' })
        Invoke-Step "Reading the executable from $one" (Join-Path $bin 'ctrx.exe') @('--code-only', $one, $to)
        $id = (Select-String -Path (Join-Path $to 'info.txt') -Pattern '^program id:\s+([0-9A-F]{16})').Matches[0].Groups[1].Value
        if (-not $Game -or $extracted) {
            $known = Select-String -Path (Join-Path $repo 'runtime\src\frontend\games.h') -Pattern "\{0x$id, `"([^`"]*)`", `"([^`"]*)`", `"([^`"]+)`""
            if (-not $known) { throw "Program id $id isn't a game Clockwork knows (runtime/src/frontend/games.h)" }
            $of = $known.Matches[0].Groups
            if ($extracted -and $of[3].Value -ne $Game) { throw "$one is $($of[3].Value), which has its own code: run this again for it, without -Also" }
            $Game = $of[3].Value
            if ($of[1].Value -ne 'yw2') { Write-Warning "$($of[1].Value) isn't Yo-kai Watch 2: its code can be made, but the application doesn't play it" }
            Write-Host "== Version: $($of[2].Value) ($Game)"
        }
        $extracted += $to
        $programs += "0x$id"
    }
    if (@($programs | Select-Object -Unique).Count -ne $programs.Count) { throw 'Both dumps are the same version' }
    $generated = Join-Path $Work "generated-$Game"
    Invoke-Step 'Translating its code to C' (Join-Path $bin 'recomp.exe') (@('emit', $extracted[0], $generated) + @($extracted | Select-Object -Skip 1))
    $dumpOptions = @("-DGAME=$Game", "-DGAME_PROGRAMS=$($programs -join ';')", "-DGENERATED_DIR=$($generated -replace '\\', '/')")
}

$build = Join-Path $Work $(if ($ApplicationOnly) { 'application' } else { "build-$Game" })
$options = @('-S', $vita, '-B', $build, '-G', 'Ninja') + $dumpOptions
foreach ($o in @(@('CLOCKWORK_ART', $Art), @('FUNCTION_ORDER', $Order))) {
    if ($o[1]) { $options += "-D$($o[0])=$((Resolve-Path -LiteralPath $o[1]).ProviderPath -replace '\\', '/')" }
}
Invoke-Step 'Configuring' 'cmake' $options
Invoke-Step "Compiling for the Vita ($Jobs at a time)" 'ninja' @('-C', $build, '-j', "$Jobs")

# what goes where on the console
$vpk = Join-Path $Work 'yokai-watch-2-vita.vpk'
Copy-Item (Join-Path $build 'clockwork.vpk') $vpk -Force
Write-Host ''
Write-Host ("== The application, to install with VitaShell. Nothing of the game is in it, and it is the same for every version: {0} ({1:N1} MB)" -f $vpk, ((Get-Item $vpk).Length / 1MB))
if ($Art) {
    $mine = Join-Path $Work 'yokai-watch-2-vita-mine.vpk'
    Copy-Item (Join-Path $build 'clockwork-mine.vpk') $mine -Force
    Write-Host "== The same with your own pictures on the home screen, for you alone: $mine"
}
if (-not $ApplicationOnly) {
    $rom = Join-Path $Work 'ykw2\rom'
    New-Item -ItemType Directory -Force $rom | Out-Null
    Copy-Item (Join-Path $build "$Game.suprx") (Join-Path $rom "$Game.suprx") -Force
    if ($Programs) { Copy-Item (Resolve-Path -LiteralPath $Programs).ProviderPath (Join-Path $rom 'programs.bin') -Force }
    Write-Host ("== The code of your version, for you alone: {0} ({1:N1} MB)" -f (Join-Path $rom "$Game.suprx"), ((Get-Item (Join-Path $rom "$Game.suprx")).Length / 1MB))
    Write-Host '   It goes in ux0:data/ykw2/rom/ on the console, and so does your dump. With VitaShell''s FTP open, on this PC:'
    Write-Host "     python vita\tools\send_dump.py <the console's IP> `"$Dump`" $Game.3ds"
    Write-Host "     python vita\tools\send_dump.py <the console's IP> `"$(Join-Path $rom "$Game.suprx")`" $Game.suprx"
}
