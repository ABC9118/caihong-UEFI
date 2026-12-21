@echo off
rem touch-install.cmd - WinPE startup hook (called from startnet.cmd AND username.bat).
rem Pure-cmd liveness marker first, so a missing PowerShell still leaves evidence on the ESP.
setlocal enabledelayedexpansion
set "ESP="
for %%v in (S T U V W) do (
  if not defined ESP (
    mountvol %%v: /S >nul 2>&1
    if exist "%%v:\EFI\Microsoft\Boot\bcd" set "ESP=%%v:"
  )
)
if not defined ESP set "ESP=X:"
if not exist "!ESP!\caihong" mkdir "!ESP!\caihong" 2>nul
set "LOG=!ESP!\caihong\touch-boot.txt"
>>"!LOG!" echo [!date! !time!] hook alive, ESP=!ESP!, src=%~dp0
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-touch.ps1"
>>"!LOG!" echo [!date! !time!] powershell exit=%ERRORLEVEL%
endlocal
exit /b 0
