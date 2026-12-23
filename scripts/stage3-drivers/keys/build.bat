@echo off
setlocal enabledelayedexpansion
rem ============================================================================
rem  caihongkeys build - read-only SPMI key driver (ARM64 WDM).
rem  Same toolchain as caihongprobe: MSVC cl (ARM64 cross) against WDK km headers.
rem  Device is a legacy control device (no PnP), so no INF/kernel-PnP needed.
rem ============================================================================
set "W10=C:\PROGRA~2\Windows Kits\10"

set "WV="
for /f "delims=" %%v in ('dir /b /ad /o-n "%W10%\Include" 2^>nul') do (
  if not defined WV if exist "%W10%\Include\%%v\km\wdm.h" set "WV=%%v"
)
if not defined WV ( echo [ERR] WDK km headers not found under %W10% - install WDK & exit /b 1 )
echo [cfg] WDK=%WV%

set "VSWHERE=C:\PROGRA~2\Microsoft Visual Studio\Installer\vswhere.exe"
"%VSWHERE%" -latest -products * -property installationPath > "%TEMP%\_vs_keys.txt" 2>nul
set "VS="
set /p VS=<"%TEMP%\_vs_keys.txt"
if not defined VS ( echo [ERR] VS not found & exit /b 1 )
set "VCVARS=%VS%\VC\Auxiliary\Build\vcvarsamd64_arm64.bat"
if not exist "%VCVARS%" ( echo [ERR] %VCVARS% missing & exit /b 1 )
call "%VCVARS%" >nul
if errorlevel 1 ( echo [ERR] vcvars failed & exit /b 1 )

if not exist out mkdir out
cl /nologo /kernel /GS- /W3 /O2 /Zi /c /EHs- /EHa- /D_ARM64_ /DARM64 /D_WIN64 ^
   /DNTDDI_VERSION=0x0A00000C /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 /DPOOL_NX_OPTIN=1 /DDBG=1 ^
   /I"%W10%\Include\%WV%\km" /I"%W10%\Include\%WV%\shared" ^
   /Fo:out\ caihongkeys.c
if errorlevel 1 ( echo [ERR] compile failed & exit /b 1 )

link /nologo /DRIVER:WDM /SUBSYSTEM:NATIVE,10.0 /ENTRY:DriverEntry /NODEFAULTLIB /MACHINE:ARM64 ^
  /DYNAMICBASE /OUT:out\caihongkeys.sys /PDB:out\caihongkeys.pdb out\caihongkeys.obj ^
  /LIBPATH:"%W10%\Lib\%WV%\km\arm64" ntoskrnl.lib hal.lib BufferOverflowFastFailK.lib libcntpr.lib
if errorlevel 1 ( echo [ERR] link failed & exit /b 1 )

echo [OK] built out\caihongkeys.sys
exit /b 0
