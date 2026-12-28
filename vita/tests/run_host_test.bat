@echo off
rem usage: run_host_test.bat <build folder> <generated C folder> <code.bin>
rem Builds and runs vita\tests\host_test.cpp as a 32-bit program, with Visual Studio's build tools.
setlocal
set "HERE=%~dp0"
set "RT=%HERE%..\..\runtime"
set "OUT=%~f1"
set "GEN=%~f2"
set "CODE=%~f3"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo Visual Studio Build Tools not found & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul || exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%OUT%"
set "FLAGS=/nologo /O2 /MP /fp:precise /DRECOMP_PAGED_MEMORY /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /I"%RT%\include" /I"%RT%\src" /I"%HERE%..\src" /I"%GEN%""
cl %FLAGS% /std:c17 /w /c "%RT%\src\arm_ops.c" "%HERE%demo\thumb.c" "%GEN%\*.c" || exit /b 1
cl %FLAGS% /std:c++20 /EHsc /W3 /c "%HERE%host_test.cpp" "%HERE%..\src\memory_paged.cpp" "%HERE%..\src\selftest.cpp" "%RT%\src\log.cpp" || exit /b 1
link /nologo /out:host_test.exe *.obj || exit /b 1
"%OUT%\host_test.exe" "%CODE%"
