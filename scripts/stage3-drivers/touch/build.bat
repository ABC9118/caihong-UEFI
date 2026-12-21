@echo off
rem ============================================================================
rem  caihongtouch build - NT36532 WDM HID touch minidriver (ARM64).
rem  Mirrors probe/build.bat cl/link style; sources ported from TB710FU tb710touch.c
rem  (WDK wdm_arm64.h is self-contained; the fw blob header is generated here from
rem  fw\FW_NT36532_HUAXING.img by gen_fw_blob.py).
rem ============================================================================
setlocal enabledelayedexpansion
cd /d "%~dp0"
set "W10=C:\PROGRA~2\Windows Kits\10"

set "WV="
for /f "delims=" %%v in ('dir /b /ad /o-n "%W10%\Include" 2^>nul') do (
  if not defined WV if exist "%W10%\Include\%%v\km\wdm.h" set "WV=%%v"
)
if not defined WV ( echo [ERR] WDK km headers not found under %W10% - install WDK & exit /b 1 )
echo [cfg] WDK=%WV%

python gen_fw_blob.py fw\FW_NT36532_HUAXING.img nvt_fw_blob.h
if errorlevel 1 ( echo [ERR] gen_fw_blob failed & exit /b 1 )

set "VSWHERE=C:\PROGRA~2\Microsoft Visual Studio\Installer\vswhere.exe"
"%VSWHERE%" -latest -products * -property installationPath > "%TEMP%\_vs_touch.txt" 2>nul
set "VS="
set /p VS=<"%TEMP%\_vs_touch.txt"
if not defined VS ( echo [ERR] VS not found & exit /b 1 )
set "VCVARS=%VS%\VC\Auxiliary\Build\vcvarsamd64_arm64.bat"
if not exist "%VCVARS%" ( echo [ERR] %VCVARS% missing - install VS "C++ ARM64 build tools" & exit /b 1 )
call "%VCVARS%" >nul
if errorlevel 1 ( echo [ERR] vcvars failed & exit /b 1 )

if not exist out mkdir out
cl /nologo /kernel /std:c11 /GS- /W3 /O2 /Zi /c /EHs- /EHa- /D_ARM64_ /DARM64 /D_WIN64 /DNTDDI_VERSION=0x0A00000C /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 /DDBG=1 /DPOOL_NX_OPTIN=1 ^
   /I"%W10%\Include\%WV%\km" /I"%W10%\Include\%WV%\shared" /Fo:out\ caihongtouch.c
if errorlevel 1 ( echo [ERR] compile failed & exit /b 1 )
link /nologo /DRIVER:WDM /SUBSYSTEM:NATIVE,10.0 /ENTRY:DriverEntry /NODEFAULTLIB /MACHINE:ARM64 /DYNAMICBASE /OUT:out\caihongtouch.sys /PDB:out\caihongtouch.pdb out\caihongtouch.obj ^
   /LIBPATH:"%W10%\Lib\%WV%\km\arm64" ntoskrnl.lib hal.lib hidclass.lib ntstrsafe.lib BufferOverflowFastFailK.lib libcntpr.lib
if errorlevel 1 ( echo [ERR] link failed & exit /b 1 )
copy /y caihongtouch.inf out\ >nul
echo [OK] built out\caihongtouch.sys
exit /b 0
