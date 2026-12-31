@echo off
rem usage: run_languages_test.bat <build folder>: the menu for the language of the game, which it writes there as language_*.png
setlocal
set "HERE=%~dp0"
set "OUT=%~f1"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo Visual Studio Build Tools not found & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul || exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%OUT%"
cl /nologo /std:c++20 /EHsc /O2 /W3 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /utf-8 /I"%HERE%..\src" /I"%HERE%..\..\runtime\src" /Fe:languages_test.exe "%HERE%languages_test.cpp" "%HERE%..\src\languages.cpp" "%HERE%..\src\canvas.cpp" || exit /b 1
"%OUT%\languages_test.exe" .
