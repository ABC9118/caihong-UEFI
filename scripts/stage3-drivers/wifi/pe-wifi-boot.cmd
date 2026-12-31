@echo off
setlocal EnableExtensions

rem One-time WinPE launch stub for the WCN7850 Wi-Fi live harness (packages
rem on the ESP; no WIM rebuild needed). Wire into winpeshl.ini [LaunchApps]
rem after wpeinit.exe like the touch stub, or run manually inside PE.
rem Requires the one-time deploy-wifi-uefi.ps1 boot-chain swap first.
set "ESP="
mountvol S: /s >nul 2>&1
for %%D in (S T U V W X Y Z D E F G H I J K L M N O P Q R) do (
  if not defined ESP if exist "%%D:\EFI\Microsoft\Boot\bcd" set "ESP=%%D:"
)

if not defined ESP exit /b 0
set "LIVE=%ESP%\caihong\wifi-live"
if not exist "%LIVE%\pe-wifi-live.ps1" exit /b 0

"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" ^
  -NoProfile -ExecutionPolicy Bypass -File "%LIVE%\pe-wifi-live.ps1"
exit /b %ERRORLEVEL%
