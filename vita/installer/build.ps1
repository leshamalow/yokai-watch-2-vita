<#
.SYNOPSIS
Makes the installer for Windows: one .exe with the application (.vpk), the recompiler and what goes with the game's code. Nothing of the game is in it.
It is compiled by the C# compiler that is in every Windows.

.EXAMPLE
.\build.ps1 -Vpk "C:\Users\me\clockwork-build\yokai-watch-2-vita.vpk"
The .vpk is the one of `build_game.ps1 -ApplicationOnly`.
#>
param(
    [Parameter(Mandatory = $true)][string]$Vpk,
    [string]$Work = (Join-Path $HOME 'clockwork-build')
)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$vita = Split-Path $here -Parent
$repo = Split-Path $vita -Parent
$Vpk = (Resolve-Path -LiteralPath $Vpk).ProviderPath

# for PCs without Visual C++'s libraries: they go into the programs
$env:CARGO_TARGET_DIR = Join-Path $Work 'tools-installer'
$env:RUSTFLAGS = '-C target-feature=+crt-static'
& cargo build --release --quiet --manifest-path (Join-Path $repo 'Cargo.toml') -p ctrx -p recomp
if ($LASTEXITCODE -ne 0) { throw 'Building the recompiler failed' }
$bin = Join-Path $env:CARGO_TARGET_DIR 'release'

$inside = [ordered]@{
    'ctrx.exe' = Join-Path $bin 'ctrx.exe'; 'recomp.exe' = Join-Path $bin 'recomp.exe'; 'application.vpk' = $Vpk
    'recomp.h' = Join-Path $repo 'runtime\include\recomp.h'; 'arm_ops.c' = Join-Path $repo 'runtime\src\arm_ops.c'
    'game_module.h' = Join-Path $vita 'src\game_module.h'; 'module.c' = Join-Path $vita 'module\module.c'; 'exports.yml' = Join-Path $vita 'module\exports.yml'
    'LICENSE' = Join-Path $repo 'LICENSE'
}
$out = Join-Path $Work 'Installer-Yokai-Watch-2-Vita.exe'
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$options = @('/nologo', '/target:winexe', '/platform:x64', '/optimize+', '/warn:3', '/codepage:65001', "/out:$out", "/win32icon:$(Join-Path $here 'installer.ico')",
    '/reference:System.dll', '/reference:System.Core.dll', '/reference:System.Drawing.dll', '/reference:System.Windows.Forms.dll')
foreach ($name in $inside.Keys) { $options += "/resource:$($inside[$name]),$name" }
& $csc $options (Join-Path $here '*.cs')
if ($LASTEXITCODE -ne 0) { throw 'Compiling the installer failed' }
Write-Host ("== {0} ({1:N1} MB)" -f $out, ((Get-Item $out).Length / 1MB))
