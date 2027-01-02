@echo off
rem install-drivers.cmd - interactive wrapper: runs the script, shows the
rem summary, then waits (window stays open). Log goes to install-drivers.log.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-drivers.ps1" %*
echo.
echo Done. Log: %~dp0install-drivers.log
pause
