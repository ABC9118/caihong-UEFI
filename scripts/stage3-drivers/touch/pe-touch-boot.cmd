@echo off
setlocal EnableExtensions

rem One-time WinPE launch stub.  The mutable test harness and signed driver
rem package live on the ESP, so no WIM rebuild is needed for later iterations.
set "ESP="
mountvol S: /s >nul 2>&1
for %%D in (S T U V W X Y Z D E F G H I J K L M N O P Q R) do (
  if not defined ESP if exist "%%D:\EFI\Microsoft\Boot\bcd" set "ESP=%%D:"
)

if not defined ESP exit /b 0
set "LIVE=%ESP%\caihong\touch-live"
if not exist "%LIVE%\pe-touch-live.ps1" exit /b 0

"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" ^
  -NoProfile -ExecutionPolicy Bypass -File "%LIVE%\pe-touch-live.ps1"
exit /b %ERRORLEVEL%
