@echo off
rem ============================================================================
rem  chprobe build - minimal KMDF ARM64 kernel driver (mirrors rm9 rm9hid raw cl/link).
rem  Auto-discovers WDK version, KMDF version, and VS via vswhere. Proves the
rem  write->sign->load->deploy loop; template for every real peripheral driver.
rem  Needs: WDK (km headers/libs) + VS ARM64 build tools.
rem  NOTE: uses C:\PROGRA~2 (8.3 of "Program Files (x86)") so the parentheses do
rem        not break the cmd `for /f`/`if` parser.
rem ============================================================================
setlocal enabledelayedexpansion
set "W10=C:\PROGRA~2\Windows Kits\10"

rem --- discover an SDK/WDK version that has km headers ---
set "WV="
for /f "delims=" %%v in ('dir /b /ad /o-n "%W10%\Include" 2^>nul') do (
  if not defined WV if exist "%W10%\Include\%%v\km\wdm.h" set "WV=%%v"
)
if not defined WV ( echo [ERR] WDK km headers not found under %W10% - install WDK & exit /b 1 )

rem --- discover a KMDF version dir for arm64 ---
set "KV="
for /f "delims=" %%k in ('dir /b /ad /o-n "%W10%\Lib\wdf\kmdf\arm64" 2^>nul') do ( if not defined KV set "KV=%%k" )
if not defined KV ( echo [ERR] KMDF arm64 libs not found & exit /b 1 )
for /f "tokens=1,2 delims=." %%a in ("%KV%") do ( set "KM=%%a" & set "Km=%%b" )
echo [cfg] WDK=%WV% KMDF=%KV% (major=%KM% minor=%Km%)

rem --- locate VS via vswhere (path has no parens) ---
set "VSWHERE=C:\PROGRA~2\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" ( echo [ERR] vswhere missing & exit /b 1 )
"%VSWHERE%" -latest -products * -property installationPath > "%TEMP%\_vs.txt" 2>nul
set "VS="
set /p VS=<"%TEMP%\_vs.txt"
if not defined VS ( echo [ERR] VS not found & exit /b 1 )
set "VCVARS=%VS%\VC\Auxiliary\Build\vcvarsamd64_arm64.bat"
if not exist "%VCVARS%" ( echo [ERR] %VCVARS% missing - install VS "C++ ARM64 build tools" & exit /b 1 )
call "%VCVARS%" >nul
if errorlevel 1 ( echo [ERR] vcvars failed & exit /b 1 )

if not exist out mkdir out
cl /nologo /kernel /GS- /W3 /O2 /Zi /c /EHs- /EHa- /D_ARM64_ /DARM64 /D_WIN64 /DNTDDI_VERSION=0x0A00000C /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 /DPOOL_NX_OPTIN=1 /DDBG=0 /DKMDF_VERSION_MAJOR=%KM% /DKMDF_VERSION_MINOR=%Km% ^
   /I"%W10%\Include\%WV%\km" /I"%W10%\Include\%WV%\shared" /I"%W10%\Include\wdf\kmdf\%KV%" /Fo:out\ probe.c
if errorlevel 1 ( echo [ERR] compile failed & exit /b 1 )
link /nologo /DRIVER:WDM /SUBSYSTEM:NATIVE /ENTRY:FxDriverEntry /NODEFAULTLIB /MACHINE:ARM64 /OUT:out\probe.sys /PDB:out\probe.pdb out\probe.obj ^
   /LIBPATH:"%W10%\Lib\%WV%\km\arm64" /LIBPATH:"%W10%\Lib\wdf\kmdf\arm64\%KV%" ntoskrnl.lib hal.lib WdfDriverEntry.lib WdfLdr.lib ntstrsafe.lib BufferOverflowFastFailK.lib libcntpr.lib
if errorlevel 1 ( echo [ERR] link failed & exit /b 1 )
echo [OK] built out\probe.sys
exit /b 0
