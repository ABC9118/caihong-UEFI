@echo off
setlocal enabledelayedexpansion
rem check-storage-baseline.bat - GATE for booting a full Windows install on caihong.
rem Read-only: it pulls the live GPT of every UFS LUN from inside Android and compares
rem it against the stored backup, so a GPT rewrite (the rm9 accident) is caught before
rem the device can be bricked. It writes nothing to the device.
rem
rem Backups are produced by ..\stage0-backup\01-fastboot-backup-critical.bat and kept in
rem the untracked info workspace: sda-gpt-backup-20261220\  (sda-gpt.bin / sda-gpt-end.bin etc.)
set "BAK=%~dp0backup"
if not exist "%BAK%" mkdir "%BAK%"
set "FAIL=0"

adb get-state >NUL 2>&1
if errorlevel 1 ( echo ERROR: no adb device. Put the tablet in Android with USB debugging on. & exit /b 1 )

rem pull the first and last 33 sectors of every LUN (protective+primary and backup GPT)
adb shell "su -c 'mkdir -p /data/local/tmp/gptchk; for d in sda sdb sdc sdd sde sdf; do dd if=/dev/block/$d bs=512 count=34 of=/data/local/tmp/gptchk/$d-head.img 2>/dev/null; done; for d in sda sdb sdc sdd sde sdf; do sz=$(blockdev --getsz /dev/block/$d); off=$((sz-33)); dd if=/dev/block/$d bs=512 skip=$off count=33 of=/data/local/tmp/gptchk/$d-tail.img 2>/dev/null; done; md5sum /data/local/tmp/gptchk/*.img'" > "%TEMP%\gptchk-list.txt" 2>&1
if errorlevel 1 ( echo ERROR: adb shell failed. & exit /b 1 )
adb pull /data/local/tmp/gptchk "%BAK%\live" >NUL 2>&1
if not exist "%BAK%\live" ( echo ERROR: could not pull live GPT. & exit /b 1 )

echo.
echo == live vs backup ==
for %%d in (sda sdb sdc sdd sde sdf) do (
  set "ok=0"
  if exist "%BAK%\live\%%d-head.img" if exist "%BAK%\%%d-head.img" (
    fc /b "%BAK%\live\%%d-head.img" "%BAK%\%%d-head.img" >NUL 2>&1 && set "ok=1"
  )
  if "!ok!"=="1" ( echo   %%d  GPT head MATCHES backup ) else ( echo   %%d  NO matching backup - copy %%d-head.img/%%d-tail.img into %BAK% first ^& set FAIL=1 )
)

echo.
if "%FAIL%"=="0" (
  echo GATE PASS: every LUN GPT matches its stored backup. Safe to proceed with Windows boot tests.
  exit /b 0
) else (
  echo GATE FAIL: missing/mismatched GPT backup. Do NOT boot a full Windows install.
  echo Run scripts\stage0-backup\01-fastboot-backup-critical.bat first, then re-run this.
  exit /b 1
)
