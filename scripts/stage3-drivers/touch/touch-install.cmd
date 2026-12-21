@echo off
rem touch-install.cmd - WinPE hook. Launched by startnet.cmd in a SEPARATE window so
rem wpeinit never waits for us (a same-console "start /b" blocked the PE shell).
rem All real work + logging is in install-touch.ps1, which finds the ESP by volume
rem GUID path (no drive letter / no mountvol /S dependency).
setlocal enabledelayedexpansion
>>"X:\caihong-alive.txt" echo [%date% %time%] touch-install.cmd started src=%~dp0
set "CH_SRC=%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-touch.ps1" >>"X:\caihong-ps.txt" 2>&1
>>"X:\caihong-alive.txt" echo [%date% %time%] powershell exit=!ERRORLEVEL!
endlocal
exit /b 0
