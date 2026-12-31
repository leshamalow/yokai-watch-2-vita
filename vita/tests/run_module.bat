@echo off
rem usage: run_module.bat <build folder of run_headless.bat>: the game's code as a file of its own, game.dll, for headless.exe with GAME_FILE=game.dll:
rem what vita/CMakeLists.txt makes for the console. To be kept, like all that comes from the game
setlocal
set "HERE=%~dp0"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo Visual Studio Build Tools not found & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul || exit /b 1
cd /d "%~f1" || exit /b 1
if not exist module mkdir module
cl /nologo /O2 /std:c17 /W3 /DRECOMP_PAGED_MEMORY /DGAME_BINARY=\"yw2_eur\" /DGAME_PROGRAMS=0x00040000001B2900ULL /I"%HERE%..\src" /I"%HERE%..\..\runtime\include" /Fomodule\ /c "%HERE%..\module\module.c" "%HERE%..\..\runtime\src\arm_ops.c" || exit /b 1
link /nologo /dll /out:game.dll /export:module_start /dynamicbase:no /base:0x60000000 game\*.obj module\*.obj || exit /b 1
