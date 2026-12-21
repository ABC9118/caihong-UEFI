@echo off
rem touch-install.cmd - WinPE startup hook (called from StartAllBack\username.bat).
cd /d "%~dp0"
if exist "%~dp0install-touch.ps1" powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-touch.ps1"
exit /b 0
