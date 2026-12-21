@echo off
rem ============================================================================
rem  caihong stage-3 ESP bootstrap dispatcher.
rem  Runs on the FAT ESP (S:) as SYSTEM: once from SetupComplete.cmd (first boot)
rem  and on every boot from an ONSTART scheduled task. NO keyboard/touch needed.
rem  Control plane lives entirely on the ESP (FAT): edit files from Android, drop
rem  flag files to steer it. Outputs go to <this dir>\logs (read from Android).
rem ============================================================================
setlocal
set BASE=%~dp0
set LOG=%BASE%logs
if not exist "%LOG%" mkdir "%LOG"

rem Global kill-switch: put an empty skip.txt on the ESP to stop the loop.
if exist "%BASE%skip.txt" exit /b 0

echo ==== run.cmd %date% %time% ==== >>"%LOG%\loop.log"

rem Which stage to run: read stage.txt (default 00 = recon). Create/edit from Android.
set STAGE=00
if exist "%BASE%stage.txt" set /p STAGE=<"%BASE%stage.txt"

if "%STAGE%"=="00" call "%BASE%recon.cmd" "%LOG%"
if "%STAGE%"=="01" call "%BASE%gpu.cmd"   "%LOG%"
if "%STAGE%"=="02" call "%BASE%probe.cmd" "%LOG%"

rem Reboot ONLY if we were explicitly told to (drop reboot.txt from Android). Never
rem auto-reboots, so it can't cause a boot loop on its own.
if exist "%BASE%reboot.txt" (
  del "%BASE%reboot.txt"
  echo reboot requested %date% %time% >>"%LOG%\loop.log"
  shutdown /r /t 3 /c caihong-loop-reboot
)

exit /b 0
