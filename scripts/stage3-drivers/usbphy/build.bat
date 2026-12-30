@echo off
rem ============================================================================
rem  caihongusbphy build - SM8650 USB PHY bring-up kernel driver (ARM64).
rem  Same toolchain as caihongtouch: clang --target=aarch64-pc-windows-msvc
rem  + lld-link against WDK km\arm64, freestanding wdm_arm64.h (shared with
rem  caihongtouch via ..\touch). Default = READ-ONLY probe build
rem  (USBPHY_WRITE_SEQ=0, zero write risk). Pass "write" as the first
rem  argument to compile the full rm9 write sequence (USBPHY_WRITE_SEQ=1).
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
set "GATE=-D USBPHY_WRITE_SEQ=0"
if /i "%~1"=="write" set "GATE=-D USBPHY_WRITE_SEQ=1"
echo [cfg] gate=%GATE%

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
rem [diag] gate machine-proof: write-sequence strings exist only inside
rem #if USBPHY_WRITE_SEQ, so they must be ABSENT from the default build.
echo [diag] gate proof:
findstr /c:"VERDICT: PCS LOCKED" out\caihongusbphy.sys >nul 2>&1 && echo SYS_HAS_WRITE_SEQ_BUG || echo SYS_NO_WRITE_SEQ_OK
findstr /c:"aborting write sequence" out\caihongusbphy.sys >nul 2>&1 && echo SYS_HAS_WRITE_SEQ_BUG2 || echo SYS_NO_WRITE_SEQ_OK2
findstr /c:"CAIHONGUSBPHY: " out\caihongusbphy.sys >nul 2>&1 && echo SYS_HAS_PHYLOG_OK || echo SYS_MISSING_PHYLOG_BUG
exit /b 0
