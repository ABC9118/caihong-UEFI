@echo off
setlocal
rem caihongprobe build - LLVM clang + lld-link, ARM64 WDM, read-only probe.
cd /d "%~dp0"
set "W10=C:\PROGRA~2\Windows Kits\10"
set "WV="
for /f "delims=" %%v in ('dir /b /ad /o-n "%W10%\Include" 2^>nul') do (
  if not defined WV if exist "%W10%\Include\%%v\km\wdm.h" set "WV=%%v"
)
if not defined WV ( echo [ERR] WDK km headers not found & exit /b 1 )

set "CLANG="
for /f "delims=" %%c in ('where clang 2^>nul') do if not defined CLANG set "CLANG=%%c"
if not defined CLANG if exist "C:\Program Files\LLVM\bin\clang.exe" set "CLANG=C:\Program Files\LLVM\bin\clang.exe"
if not defined CLANG ( echo [ERR] clang not found on runner & exit /b 1 )
set "LLD="
for /f "delims=" %%c in ('where lld-link 2^>nul') do if not defined LLD set "LLD=%%c"
if not defined LLD if exist "C:\Program Files\LLVM\bin\lld-link.exe" set "LLD=C:\Program Files\LLVM\bin\lld-link.exe"
if not defined LLD ( echo [ERR] lld-link not found & exit /b 1 )

if not exist out mkdir out
"%CLANG%" --target=aarch64-pc-windows-msvc -std=c11 -O2 -ffreestanding -fno-stack-protector ^
  -fno-exceptions -fno-plt -fno-lto -mno-outline-atomics -mgeneral-regs-only ^
  -D_ARM64_ -DARM64 -DNTDDI_VERSION=0x0A00000C -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DDBG=1 ^
  -I"%W10%\Include\%WV%\km" -I"%W10%\Include\%WV%\shared" ^
  -c caihongprobe.c -o out\caihongprobe.obj
if errorlevel 1 ( echo [ERR] compile failed & exit /b 1 )

"%LLD%" /DRIVER:WDM /SUBSYSTEM:NATIVE,10.0 /ENTRY:DriverEntry /NODEFAULTLIB /MACHINE:ARM64 ^
  /OUT:out\caihongprobe.sys /PDB:out\caihongprobe.pdb out\caihongprobe.obj ^
  /LIBPATH:"%W10%\Lib\%WV%\km\arm64" ntoskrnl.lib hal.lib BufferOverflowFastFailK.lib libcntpr.lib
if errorlevel 1 ( echo [ERR] link failed & exit /b 1 )
copy /y caihongprobe.inf out\ >nul
echo [OK] built out\caihongprobe.sys
exit /b 0
