@echo off
rem probe-cycle.cmd v2 - auto-run from winpeshl inside WinPE, idempotent.
rem Phase A (harvest): copy C:\caihongprobe.log from the Windows volume to the ESP.
rem Phase B (inject) : otherwise DISM-add-driver into the Windows volume + testsigning.
rem v2 changes: writes a heartbeat file FIRST so any partial run is visible from adb;
rem finds the ESP by its content (sources\boot.wim) instead of trusting mountvol /s.

setlocal
set ESP=
for %%d in (C D E F G H I J K L M N) do if exist %%d:\sources\boot.wim set ESP=%%d
if not defined ESP (
  mountvol S: /s >nul 2>&1
  if exist S:\sources\boot.wim set ESP=S
)
if not defined ESP exit /b 1

echo cycle=entered > %ESP%:\probe-cycle.txt

rem ---- Phase A ----
for %%d in (C D E F G H I J K L M N) do (
  if exist %%d:\caihongprobe.log (
    copy /y %%d:\caihongprobe.log %ESP%:\caihongprobe.log >nul
    echo harvested-from=%%d: >> %ESP%:\probe-cycle.txt
    goto :eof
  )
)

rem ---- Phase B ----
set WV=
for %%d in (C D E F G H I J K L M N) do (
  if not "%%d:"=="%ESP%:" if exist %%d:\Windows\System32\cmd.exe set WV=%%d
)
if not defined WV (
  echo no-windows-volume >> %ESP%:\probe-cycle.txt
  goto :eof
)
if not exist %ESP%:\drivers\caihongprobe\caihongprobe.inf (
  echo esp-driver-missing >> %ESP%:\probe-cycle.txt
  goto :eof
)

dism /image:%WV%: /add-driver /driver:%ESP%:\drivers\caihongprobe\caihongprobe.inf >nul 2>&1
echo dism-exit=%ERRORLEVEL% volume=%WV%: >> %ESP%:\probe-cycle.txt
bcdedit /store %ESP%:\EFI\Microsoft\Boot\BCD /set {default} testsigning on >> %ESP%:\probe-cycle.txt 2>&1
echo cycle=inject-done >> %ESP%:\probe-cycle.txt
goto :eof
