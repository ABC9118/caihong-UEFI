@echo off
rem probe-run.cmd v3 - hooked from StartUp.cmd at the 3 rd-era proven anchors
rem (that chain DEMONSTRABLY executes - it is what printed the old English window).
rem Screen-first design: WinPE may not mount the ESP (documented constraint), so the
rem console window IS the report - one photo covers everything. ESP files + in-wim
rem driver payload are opportunistic extras, never requirements.

if exist X:\caihong-probe.flag exit /b 0
type nul > X:\caihong-probe.flag

chcp 437 >nul
title CAIHONG PROBE CYCLE v3
mode con: cols=100 lines=50
echo CAIHONG-PROBE v3 ALIVE %date% %time%

rem ---- ESP: opportunistic (needed only for the optional file channel) ----
set ESP=
for %%d in (S T U V W R Q P O N M L K J I H G F E D C) do if exist %%d:\EFI\Microsoft\Boot\BCD set ESP=%%d:
if not defined ESP (
  mountvol S: /s >nul 2>&1
  if exist S:\EFI\Microsoft\Boot\BCD set ESP=S:
)
if not defined ESP (
  for %%v in (1 2 3 4 5 6 7 8) do (
    (echo select volume %%v& echo assign letter=S)>X:\dpq.txt
    diskpart /s X:\dpq.txt >nul 2>&1
    if exist S:\EFI\Microsoft\Boot\BCD set ESP=S:
    if defined ESP goto :espok
  )
)
:espok
if defined ESP (
  echo ESP=%ESP% FILE-CHANNEL-YES
  echo v3 entered > %ESP%\probe-cycle.txt
) else (
  echo ESP=NONE SCREEN-ONLY
)

rem ---- Phase A: harvest probe log if Windows already ran it ----
set WINLOG=
for %%d in (C D E F G H I J K L M N) do if exist %%d:\caihongprobe.log set WINLOG=%%d:\caihongprobe.log
if defined WINLOG (
  echo ===PROBE-LOG-BEGIN=== volume=%WINLOG:~0,2%
  type "%WINLOG%"
  echo ===PROBE-LOG-END===
  if defined ESP copy /y "%WINLOG%" %ESP%\caihongprobe.log >nul
  goto :done
)

rem ---- Phase B: inject probe driver (payload ships inside this wim) ----
set DRV=X:\Program Files\StartAllBack\caihong\drivers\caihongprobe.inf
if not exist "%DRV%" (
  echo ERR-PAYLOAD-MISSING
  goto :done
)
set WV=
for %%d in (C D E F G H I J K L M N) do if exist %%d:\Windows\System32\cmd.exe set WV=%%d:
if not defined WV (
  echo NO-WINDOWS-VOLUME
  goto :done
)
echo INJECTING %WV% ...
dism /image:%WV% /add-driver /driver:"%DRV%" >nul 2>&1
echo DISM-EXIT=%ERRORLEVEL% VOLUME=%WV%
if defined ESP bcdedit /store %ESP%\EFI\Microsoft\Boot\BCD /set {default} testsigning on >nul 2>&1
echo NEXT: boot full Windows for ~2 min, then boot PE again to harvest.

:done
echo ===CYCLE-END %time%===
