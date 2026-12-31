@echo off
rem usage: run_headless.bat <build folder> <generated C folder> <game name, such as yw2_eur>
rem Builds vita\tests\headless.cpp with Visual Studio's build tools, 32-bit like the Vita. The game's own
rem code is built once, into <build folder>\game, and kept.
setlocal
set "HERE=%~dp0"
set "RT=%HERE%..\..\runtime"
set "OUT=%~f1"
set "GEN=%~f2"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo Visual Studio Build Tools not found & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul || exit /b 1
if not exist "%OUT%\game" mkdir "%OUT%\game"
set "FLAGS=/nologo /MP5 /fp:precise /bigobj /DRECOMP_PAGED_MEMORY /DCLOCKWORK_SHARED_DRAWS /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS"
cd /d "%OUT%\game"
if not exist lookup.obj (
    start "" /b /wait /belownormal cl %FLAGS% /Od /std:c17 /w /I"%RT%\include" /I"%GEN%" /c "%GEN%\*.c" || exit /b 1
)
cd /d "%OUT%"
> binary.c echo #include "recomp.h"
>> binary.c echo const char *const clockwork_binary = "%~3";
>> binary.c echo const RecompEntry *const clockwork_linked_functions = recomp_functions;
>> binary.c echo const size_t *const clockwork_linked_function_count = ^&recomp_function_count;
cl %FLAGS% /O2 /std:c17 /W3 /I"%RT%\include" /c binary.c "%RT%\src\arm_ops.c" || exit /b 1
rem from its own folder: with full paths the command line can get too long
cd /d "%RT%\src"
cl %FLAGS% /O2 /std:c++20 /EHsc /W1 /I"%RT%\src" /I"%RT%\include" /I"%HERE%..\src" /Fo"%OUT%\\" /c audio\dsp_hle.cpp dump.cpp hle\apt.cpp hle\cecd.cpp hle\cfg.cpp hle\dsp.cpp hle\err.cpp hle\frd.cpp hle\fs.cpp hle\gsp.cpp hle\hid.cpp hle\offline.cpp hle\ptm.cpp hle\service.cpp hle\soc.cpp hle\srv.cpp hle\stubs.cpp hle\uds.cpp hle\y2r.cpp kernel\kernel.cpp kernel\svc.cpp level5.cpp loader.cpp log.cpp mods.cpp video\lighting.cpp video\pica.cpp video\raster.cpp video\shader.cpp video\texture.cpp video\transfer.cpp video\widescreen.cpp || exit /b 1
cd /d "%HERE%..\src"
cl %FLAGS% /O2 /std:c++20 /EHsc /W1 /I"%RT%\src" /I"%RT%\include" /I. /Fo"%OUT%\\" /c ..\tests\headless.cpp memory_paged.cpp canvas.cpp languages.cpp net_stub.cpp gxm\renderer.cpp gxm\combiner.cpp gxm\lights.cpp gxm\shapes.cpp gxm\textures.cpp layout.cpp hud.cpp gxm\compose.cpp gxm\marks.cpp gxm\selfcheck.cpp ..\tests\backend_d3d11.cpp || exit /b 1
cd /d "%OUT%"
link /nologo /out:headless.exe /map /dynamicbase:no /LARGEADDRESSAWARE /STACK:16777216 *.obj game\*.obj ws2_32.lib winmm.lib d3d11.lib d3dcompiler.lib dxguid.lib || exit /b 1
echo built %OUT%\headless.exe
