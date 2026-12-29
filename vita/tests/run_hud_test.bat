@echo off
rem usage: run_hud_test.bat <build folder>: the HUD on made-up screens, which it writes there as hud_*.png
setlocal
set "HERE=%~dp0"
set "OUT=%~f1"
set "RT=%HERE%..\..\runtime"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo Visual Studio Build Tools not found & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul || exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%OUT%"
cl /nologo /std:c++20 /EHsc /O2 /W3 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DCLOCKWORK_SHARED_DRAWS /I"%HERE%..\src" /I"%RT%\src" /I"%RT%\include" /Fe:hud_test.exe "%HERE%hud_test.cpp" "%HERE%backend_d3d11.cpp" "%HERE%..\src\hud.cpp" "%HERE%..\src\gxm\compose.cpp" "%HERE%..\src\gxm\marks.cpp" "%HERE%..\src\gxm\textures.cpp" "%RT%\src\video\texture.cpp" "%RT%\src\log.cpp" /link d3d11.lib d3dcompiler.lib dxguid.lib || exit /b 1
"%OUT%\hud_test.exe" .
