@echo off
rem ============================================================================
rem  CHPROBE build - minimal KMDF ARM64 kernel driver, mirrors rm9's rm9hid build
rem  (raw cl/link, no VS project). Proves the whole write->sign->load->deploy loop
rem  AND that a Windows driver can issue an SMC to feed the Gunyah watchdog.
rem  REQUIRES: Windows Driver Kit (WDK) installed + VS with "C++ ARM64 build tools".
rem ============================================================================
setlocal
set "WDK=C:\Program Files (x86)\Windows Kits\10"
set "WV=10.0.26100.0"
set "KV=1.31"

rem find vcvarsamd64_arm64 for whatever VS year is present (2022/2026/...)
set "VCVARS="
for %%Y in (2026 2022) do for %%E in (Community Professional Enterprise) do (
  if exist "C:\Program Files\Microsoft Visual Studio\%%Y\%%E\VC\Auxiliary\Build\vcvarsamd64_arm64.bat" (
    set "VCVARS=C:\Program Files\Microsoft Visual Studio\%%Y\%%E\VC\Auxiliary\Build\vcvarsamd64_arm64.bat"
  )
)
if "%VCVARS%"=="" ( echo [ERR] vcvarsamd64_arm64.bat not found - install VS ARM64 build tools & exit /b 1 )
if not exist "%WDK%\Include\%WV%\km\wdm.h" ( echo [ERR] WDK km headers missing at %WDK%\Include\%WV%\km - install the WDK & exit /b 1 )
call "%VCVARS%" >nul
if errorlevel 1 ( echo [ERR] vcvars failed & exit /b 1 )

if not exist out mkdir out
cl /nologo /kernel /GS- /W3 /O2 /Zi /c /EHs- /EHa- /D_ARM64_ /DARM64 /D_WIN64 /DNTDDI_VERSION=0x0A00000C /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 /DPOOL_NX_OPTIN=1 /DDBG=0 /DKMDF_VERSION_MAJOR=1 /DKMDF_VERSION_MINOR=%KV% ^
   /I"%WDK%\Include\%WV%\km" /I"%WDK%\Include\%WV%\shared" /I"%WDK%\Include\wdf\kmdf\%KV%" /Fo:out\ probe.c
if errorlevel 1 ( echo [ERR] compile failed & exit /b 1 )
link /nologo /DRIVER:WDM /SUBSYSTEM:NATIVE /ENTRY:FxDriverEntry /NODEFAULTLIB /MACHINE:ARM64 /OUT:out\probe.sys /PDB:out\probe.pdb out\probe.obj ^
   /LIBPATH:"%WDK%\Lib\%WV%\km\arm64" /LIBPATH:"%WDK%\Lib\wdf\kmdf\arm64\%KV%" ntoskrnl.lib hal.lib WdfDriverEntry.lib WdfLdr.lib ntstrsafe.lib BufferOverflowFastFailK.lib libcntpr.lib
if errorlevel 1 ( echo [ERR] link failed & exit /b 1 )

echo [OK] built out\probe.sys
echo [next] sign it:   signtool sign /fd sha256 /n "CHTEST" out\probe.sys   (test cert)
echo [next] test-signing must be ON on the guest:  bcdedit /set {default} testsigning on
exit /b 0
