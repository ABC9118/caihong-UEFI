@echo off
rem touch-install.cmd - WinPE hook (startnet.cmd launches it in its OWN window, so
rem wpeinit does not wait -> the PE desktop still appears).
rem Runs install-touch.ps1, then leaves the whole transcript on screen (the window is
rem kept open by cmd /k) because WinPE may not be able to write to the ESP at all.
setlocal enabledelayedexpansion
rem StartUp.cmd calls this from BOTH :SystemCode and :AdminCode -> run once per boot.
if exist "X:\caihong-once.flag" exit /b 0
type nul >"X:\caihong-once.flag"
set "CH_SRC=%~dp0"
echo [caihong] running install-touch.ps1 ...
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-touch.ps1"
set "CH_RC=!ERRORLEVEL!"
echo.
echo [caihong] install-touch.ps1 exit=!CH_RC!  -- transcript below (X:\caihong-touch-log.txt)
if exist "X:\caihong-touch-log.txt" type "X:\caihong-touch-log.txt"
echo.
echo [caihong] done. leave this window open for a photo; it also lives at \caihong\touch-log.txt if the ESP was writable.
endlocal
