@echo off
rem usage: run_home_test.bat <build folder>: where the player's files are looked for, and what is said when one is missing, which it writes there as notice_*.png
setlocal
set "HERE=%~dp0"
set "OUT=%~f1"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo Visual Studio Build Tools not found & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul || exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%OUT%"
cl /nologo /std:c++20 /EHsc /O2 /W3 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /utf-8 /I"%HERE%..\src" /I"%HERE%..\..\runtime\include" /I"%HERE%..\..\runtime\src" /Fe:home_test.exe "%HERE%home_test.cpp" "%HERE%..\src\home.cpp" "%HERE%..\src\notices.cpp" "%HERE%..\src\canvas.cpp" || exit /b 1
"%OUT%\home_test.exe" .
