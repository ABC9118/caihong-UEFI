@echo off
setlocal EnableExtensions

rem One-time WinPE launch stub for caihongusbphy.  The mutable test harness and
rem signed driver package live on the ESP, so no WIM rebuild is needed for later
rem iterations.  Wire into winpeshl.ini [LaunchApps] after wpeinit.exe (same as
rem the touch stub caihong-touch-boot.cmd), or run manually inside PE.
set "ESP="
mountvol S: /s >nul 2>&1
for %%D in (S T U V W X Y Z D E F G H I J K L M N O P Q R) do (
  if not defined ESP if exist "%%D:\EFI\Microsoft\Boot\bcd" set "ESP=%%D:"
)

if not defined ESP exit /b 0
set "LIVE=%ESP%\caihong\usbphy-live"
if not exist "%LIVE%\pe-usbphy-live.ps1" exit /b 0

"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" ^
  -NoProfile -ExecutionPolicy Bypass -File "%LIVE%\pe-usbphy-live.ps1"
exit /b %ERRORLEVEL%
