@echo off
rem ============================================================================
rem  caihongusbphy build - SM8650 USB PHY bring-up kernel driver (ARM64).
rem  Same toolchain as caihongtouch: clang --target=aarch64-pc-windows-msvc
rem  + lld-link against WDK km\arm64, freestanding wdm_arm64.h (shared with
rem  caihongtouch via ..\touch). Default = READ-ONLY probe build
rem  (USBPHY_WRITE_STAGE=0, zero write risk). Pass 1..5 as the first argument
rem  to enable one cumulative stage: 1 clocks, 2 +eUSB2, 3 +USB3/QMP,
rem  4 +QSCRATCH VBUS override, 5 +DWC3 host role. "write" remains an alias for stage 4.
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

rem plain clang driver (not clang-cl): defines are -D, not /D
set "STAGE=%~1"
if "%STAGE%"=="" set "STAGE=0"
if /i "%STAGE%"=="write" set "STAGE=4"
echo %STAGE%| findstr /r "^[0-5]$" >nul
if errorlevel 1 ( echo [ERR] stage must be 0..5 ^(or "write"^) & exit /b 1 )
set "GATE=-D USBPHY_WRITE_STAGE=%STAGE%"
echo [cfg] gate=%GATE%

rem Optional second argument: PMIC GLINK / Type-C 5V VBUS stage.
rem   0 = off (default), 1 = read-only GLINK probe, 2 = OTG role prep, 3 = 5V boost
set "VBUS=%~2"
if "%VBUS%"=="" set "VBUS=0"
echo %VBUS%| findstr /r "^[0-3]$" >nul
if errorlevel 1 ( echo [ERR] vbus stage must be 0..3 & exit /b 1 )
set "GATE=%GATE% -D USBPHY_VBUS_STAGE=%VBUS%"
echo [cfg] vbus_gate=-D USBPHY_VBUS_STAGE=%VBUS%

rem [drift-guard] replay tables must stay byte-identical to the UEFI-side copy
fc /b ..\..\..\uefi\caihongPkg\Applications\CaiHongDiag\UsbReplayTables.h UsbReplayTables.h >nul 2>&1
if errorlevel 1 ( echo [WARN] UsbReplayTables.h differs from uefi copy - regenerate both! ) else ( echo [cfg] UsbReplayTables.h == uefi copy )

set "CLANG="
for %%c in (clang.exe) do if not defined CLANG if exist "%%~$PATH:c" set "CLANG=%%~$PATH:c"
if not defined CLANG if exist "C:\Program Files\LLVM\bin\clang.exe" set "CLANG=C:\Program Files\LLVM\bin\clang.exe"
if not defined CLANG ( echo [ERR] clang.exe not found & exit /b 1 )
set "LLD="
for %%c in (lld-link.exe) do if not defined LLD if exist "%%~$PATH:lld-link.exe" set "LLD=%%~$PATH:lld-link.exe"
if not defined LLD if exist "C:\Program Files\LLVM\bin\lld-link.exe" set "LLD=C:\Program Files\LLVM\bin\lld-link.exe"
if not defined LLD ( echo [ERR] lld-link.exe not found & exit /b 1 )
echo [cfg] CLANG=%CLANG%

if not exist out mkdir out
"%CLANG%" --target=aarch64-pc-windows-msvc -std=c11 -O0 -Wall -Wextra -ffreestanding -fno-stack-protector -fno-exceptions -mno-outline-atomics -mgeneral-regs-only -I..\touch %GATE% -c caihongusbphy.c -o out\caihongusbphy.obj
if errorlevel 1 ( echo [ERR] compile failed & exit /b 1 )
"%LLD%" /DRIVER:WDM /SUBSYSTEM:NATIVE,10.0 /ENTRY:DriverEntry /NODEFAULTLIB /MACHINE:ARM64 /DYNAMICBASE /TSAWARE:NO /RELEASE /OPT:REF /OPT:ICF /OUT:out\caihongusbphy.sys out\caihongusbphy.obj ^
   /LIBPATH:"%W10%\Lib\%WV%\km\arm64" ntoskrnl.lib hal.lib
if errorlevel 1 ( echo [ERR] link failed & exit /b 1 )
copy /y caihongusbphy.inf out\ >nul
copy /y install-usbphy.ps1 out\ >nul 2>&1
echo [OK] built out\caihongusbphy.sys (%GATE%)
rem [diag] gate machine-proof: stage strings only exist when that stage is compiled in.
echo [diag] gate proof:
findstr /c:"staged USB PHY write sequence" out\caihongusbphy.sys >nul 2>&1 && echo SYS_HAS_STAGE_WRITE || echo SYS_NO_STAGE_WRITE
findstr /c:"stage 4 enabled" out\caihongusbphy.sys >nul 2>&1 && echo SYS_HAS_STAGE4 || echo SYS_NO_STAGE4
findstr /c:"stage 5 enabled" out\caihongusbphy.sys >nul 2>&1 && echo SYS_HAS_STAGE5 || echo SYS_NO_STAGE5
findstr /c:"stage 3 enabled" out\caihongusbphy.sys >nul 2>&1 && echo SYS_HAS_STAGE3 || echo SYS_NO_STAGE3
findstr /c:"stage 2 enabled" out\caihongusbphy.sys >nul 2>&1 && echo SYS_HAS_STAGE2 || echo SYS_NO_STAGE2
findstr /c:"CAIHONGUSBPHY: " out\caihongusbphy.sys >nul 2>&1 && echo SYS_HAS_PHYLOG_OK || echo SYS_MISSING_PHYLOG_BUG
findstr /c:"VBUS stage 1" out\caihongusbphy.sys >nul 2>&1 && echo SYS_HAS_VBUS_STAGE1 || echo SYS_NO_VBUS_STAGE1
findstr /c:"VBUS stage 3" out\caihongusbphy.sys >nul 2>&1 && echo SYS_HAS_VBUS_STAGE3 || echo SYS_NO_VBUS_STAGE3
exit /b 0
