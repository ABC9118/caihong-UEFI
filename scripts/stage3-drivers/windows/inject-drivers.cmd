@echo off
rem inject-drivers.cmd - interactive wrapper for the manifest-driven injector.
rem Runs inject-drivers.ps1 (interactive, shows a per-package OK/FAIL summary),
rem then waits so the window never closes on its own.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0inject-drivers.ps1" %*
echo.
echo Done. Log: %~dp0inject.log   (auto mode logs to C:\Windows\caihong\inject.log)
pause
