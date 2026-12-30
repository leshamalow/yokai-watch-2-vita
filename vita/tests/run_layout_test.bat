@echo off
rem usage: run_layout_test.bat <build folder>
setlocal
set "HERE=%~dp0"
set "OUT=%~f1"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo Visual Studio Build Tools not found & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul || exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%OUT%"
cl /nologo /std:c++20 /EHsc /W4 /WX /I"%HERE%..\src" /I"%HERE%..\..\runtime\src" /Fe:layout_test.exe "%HERE%layout_test.cpp" "%HERE%..\src\layout.cpp" "%HERE%..\src\hud.cpp" "%HERE%marks_stub.cpp" || exit /b 1
"%OUT%\layout_test.exe" || exit /b 1
cl /nologo /std:c++20 /EHsc /W4 /WX /I"%HERE%..\src" /I"%HERE%..\..\runtime\src" /I"%HERE%..\..\runtime\include" /Fe:detail_test.exe "%HERE%detail_test.cpp" "%HERE%..\src\detail.cpp" || exit /b 1
"%OUT%\detail_test.exe" || exit /b 1
cl /nologo /std:c++20 /EHsc /W4 /WX /I"%HERE%..\src" /Fe:power_test.exe "%HERE%power_test.cpp" "%HERE%..\src\power.cpp" || exit /b 1
"%OUT%\power_test.exe"
