@echo off
rem install-drivers.cmd - double-click wrapper (will ask for Administrator).
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-drivers.ps1" %*
if errorlevel 1 pause
