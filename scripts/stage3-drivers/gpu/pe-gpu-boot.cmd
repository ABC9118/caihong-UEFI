@echo off
setlocal EnableExtensions

rem One-time WinPE launch stub for the Adreno750 GPU live harness (KMD-only
rem PE package on the ESP; no WIM rebuild needed). Wire into winpeshl.ini
rem [LaunchApps] after wpeinit.exe like the touch stub, or run manually.
rem GPU binds ACPI\QCOM0750 - the USB line must be paused; this stub passes
rem -DisableUsbphy so the usbphy dispatcher step cannot re-take the node.
set "ESP="
mountvol S: /s >nul 2>&1
for %%D in (S T U V W X Y Z D E F G H I J K L M N O P Q R) do (
  if not defined ESP if exist "%%D:\EFI\Microsoft\Boot\bcd" set "ESP=%%D:"
)

if not defined ESP exit /b 0
set "LIVE=%ESP%\caihong\gpu-live"
if not exist "%LIVE%\pe-gpu-live.ps1" exit /b 0

"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" ^
  -NoProfile -ExecutionPolicy Bypass -File "%LIVE%\pe-gpu-live.ps1" -DisableUsbphy
exit /b %ERRORLEVEL%
