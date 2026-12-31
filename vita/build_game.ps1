<#
.SYNOPSIS
Builds the PS Vita version (.vpk) of a game from your own decrypted dump. Run it yourself: nothing
is downloaded or uploaded, and the dump is only read.

.EXAMPLE
.\build_game.ps1 -Dump "D:\dumps\game.3ds" -VitaSdk "C:\vitasdk"

.NOTES
Everything made from the dump (its code, the C translated from it, the .vpk) goes in -Work, outside
the repository. It is derived from the game: keep it to yourself.
#>
param(
    [Parameter(Mandatory = $true)][string]$Dump,          # .3ds / .cci / .cxi / .cia, decrypted
    [string]$Work = (Join-Path $HOME 'clockwork-build'),  # keep it short: Windows limits path lengths
    [string]$VitaSdk = $env:VITASDK,
    [string]$ToolsPath = '',                              # a folder with cmake and ninja, if not in PATH
    [string]$Game = '',                                   # default: found from the dump's program id
    [string]$Art = '',                                    # pictures of your own for the home screen: see tools/livearea_from.ps1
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

if (-not (Test-Path -LiteralPath $Dump -PathType Leaf)) { throw "No such dump: $Dump" }
$Dump = (Resolve-Path -LiteralPath $Dump).ProviderPath
if (-not $VitaSdk -or -not (Test-Path (Join-Path $VitaSdk 'share\vita.toolchain.cmake'))) { throw 'VitaSDK not found: pass -VitaSdk <folder>' }
$env:VITASDK = $VitaSdk -replace '\\', '/'
$env:PATH = "$(Join-Path $VitaSdk 'bin');$ToolsPath;$env:PATH"
foreach ($tool in 'cargo', 'cmake', 'ninja') {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) { throw "$tool not found (add it to PATH, or pass -ToolsPath)" }
}
New-Item -ItemType Directory -Force $Work | Out-Null
$Work = (Resolve-Path -LiteralPath $Work).ProviderPath

$env:CARGO_TARGET_DIR = Join-Path $Work 'tools'
Invoke-Step 'Building the recompiler' 'cargo' @('build', '--release', '--quiet', '--manifest-path', (Join-Path $repo 'Cargo.toml'))
$bin = Join-Path $env:CARGO_TARGET_DIR 'release'

$extracted = Join-Path $Work 'extracted'
Invoke-Step 'Reading the executable from the dump' (Join-Path $bin 'ctrx.exe') @('--code-only', $Dump, $extracted)

if (-not $Game) {
    $id = (Select-String -Path (Join-Path $extracted 'info.txt') -Pattern '^program id:\s+([0-9A-F]{16})').Matches[0].Groups[1].Value
    $known = Select-String -Path (Join-Path $repo 'runtime\src\frontend\games.h') -Pattern "\{0x$id, `"[^`"]*`", `"[^`"]*`", `"([^`"]+)`""
    if (-not $known) { throw "Program id $id isn't a game Clockwork knows (runtime/src/frontend/games.h)" }
    $Game = $known.Matches[0].Groups[1].Value
}
Write-Host "== Game: $Game"

$generated = Join-Path $Work "generated-$Game"
$build = Join-Path $Work "build-$Game"
Invoke-Step 'Translating its code to C' (Join-Path $bin 'recomp.exe') @('emit', $extracted, $generated)
$options = @('-S', $vita, '-B', $build, '-G', 'Ninja', "-DGAME=$Game", "-DGENERATED_DIR=$($generated -replace '\\', '/')")
foreach ($o in @(@('CLOCKWORK_ART', $Art), @('CLOCKWORK_PROGRAMS', $Programs), @('FUNCTION_ORDER', $Order))) {
    if ($o[1]) { $options += "-D$($o[0])=$((Resolve-Path -LiteralPath $o[1]).ProviderPath -replace '\\', '/')" }
}
Invoke-Step 'Configuring' 'cmake' $options
Invoke-Step "Compiling for the Vita ($Jobs at a time)" 'ninja' @('-C', $build, '-j', "$Jobs")

$vpk = Join-Path $Work "$Game.vpk"
Copy-Item (Join-Path $build 'clockwork.vpk') $vpk -Force
$info = Get-Item $vpk
Write-Host ("== Done: {0} ({1:N1} MB)" -f $info.FullName, ($info.Length / 1MB))
