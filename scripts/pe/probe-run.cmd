@echo off
rem probe-run.cmd v4 - STORAGE RECON edition. ASCII only.
rem v3 proved the hook chain runs, but PE showed no ESP and no Windows volume.
rem v4 prints the raw diskpart disk+volume layout to the console so ONE photo
rem tells us what PE can actually see. Also sweeps leftover console windows
rem ("obsolete windows") and prints every window title it finds.

if exist "%TEMP%\caihong-probe.flag" exit /b 0
type nul > "%TEMP%\caihong-probe.flag"

chcp 437 >nul
title CAIHONG-v4
mode con: cols=100 lines=50
echo CAIHONG-PROBE v4 ALIVE %date% %time%

rem ---- close leftover caihong windows from earlier attempts ----
taskkill /f /fi "WINDOWTITLE eq CAIHONG PROBE CYCLE v3*" >nul 2>&1
taskkill /f /fi "WINDOWTITLE eq probe-cycle*" >nul 2>&1
taskkill /f /fi "WINDOWTITLE eq caihong-probe*" >nul 2>&1

rem ---- enumerate visible window titles (top 12) ----
echo ===WINDOWS===
powershell -NoProfile -Command "Get-Process | Where-Object {$_.MainWindowTitle -ne ''} | Select-Object -First 12 | ForEach-Object { Write-Output ($_.MainWindowTitle) }" 2>nul

rem ---- disk layout ----
echo ===DISKS===
(echo list disk)>X:\dp1.txt
diskpart /s X:\dp1.txt >X:\d1.txt 2>&1
findstr /i /r /c:"^ *[0-9]" /c:"error" X:\d1.txt
findstr /i /c:"no disks" /c:"cannot" X:\d1.txt

echo ===VOLUMES===
(echo list volume)>X:\dp2.txt
diskpart /s X:\dp2.txt >X:\d2.txt 2>&1
findstr /i /r /c:"^ *[0-9]" /c:"error" X:\d2.txt
findstr /i /c:"no volumes" /c:"cannot" X:\d2.txt

rem ---- try to mount every volume one by one and identify it ----
echo ===SCAN===
for %%v in (1 2 3 4 5 6 7 8 9 10 11 12) do call :tryvol %%v
goto :aftertry

:tryvol
if "%~1"=="" goto :eof
(echo select volume %~1& echo assign letter=S)>X:\dpq.txt
diskpart /s X:\dpq.txt >nul 2>&1
if not exist S:\Windows\System32\cmd.exe if not exist S:\EFI\Microsoft\Boot\BCD if not exist S:\Windows\WinSxS if exist S:\Windows echo V%~1=WINDOWS-PARTIAL
if exist S:\Windows\System32\cmd.exe (echo V%~1=WINDOWS-FOUND& set WINVOLNUM=%~1)
if exist S:\EFI\Microsoft\Boot\BCD (echo V%~1=ESP-FOUND& set ESPVOLNUM=%~1)
if not exist S:\Windows if not exist S:\EFI if exist S:\pagefile.sys echo V%~1=PAGEFILE
if not exist S:\Windows if not exist S:\EFI if not exist S:\pagefile.sys dir /a /b S:\ 2>nul | findstr /r "." >nul && echo V%~1=OTHER-ROOT
:tryvol-clean
(echo select volume %~1& echo remove letter=S)>X:\dpr.txt
diskpart /s X:\dpr.txt >nul 2>&1
goto :eof

:aftertry

rem ---- remount discovered volumes so injection/harvest can use them ----
if defined WINVOLNUM call :remount %WINVOLNUM% W
if defined ESPVOLNUM call :remount %ESPVOLNUM% V
goto :afterremount

:remount
(echo select volume %~1& echo assign letter=%~2)>X:\dpm.txt
diskpart /s X:\dpm.txt >nul 2>&1
echo REMOUNT-%~2=volume%~1
goto :eof

:afterremount

rem ---- ESP opportunistic ----
set ESP=
for %%d in (V W S T U R Q P O N M L K J I H G F E D C) do if exist %%d:\EFI\Microsoft\Boot\BCD set ESP=%%d:
if defined ESP (
  echo ESP=%ESP% FILE-CHANNEL-YES
) else (
  echo ESP=NONE
)

rem ---- Phase P: load caihongprobe driver IN PE, dump registers to ramdisk ----
rem PE has no disk, so the driver (rebuilt to log to \SystemRoot) writes X:\Windows\caihongprobe.log.
set PINF=X:\Program Files\StartAllBack\caihong\drivers\caihongprobe.inf
if not exist "%PINF%" (
  echo PROBE-INF-MISSING
) else (
  echo PROBE-LOADING ...
  pnputil /add-driver "%PINF%" /install >X:\pp.txt 2>&1
  echo PNPUTIL-EXIT=%ERRORLEVEL%
  timeout /t 5 /nobreak >nul
)
if exist X:\Windows\caihongprobe.log (
  echo ===PROBE-LOG-BEGIN=== ramdisk
  type X:\Windows\caihongprobe.log
  echo ===PROBE-LOG-END===
  goto :done
)
echo NO-PROBE-LOG
if exist X:\pp.txt ( echo ---pnputil tail--- & powershell -NoProfile -Command "Get-Content X:\pp.txt -Tail 6" 2>nul )

rem ---- Phase A: harvest probe log if Windows already ran it ----
set WINLOG=
for %%d in (W S C D E F G H I J K L M N) do if exist %%d:\caihongprobe.log set WINLOG=%%d:\caihongprobe.log
if defined WINLOG (
  echo ===PROBE-LOG-BEGIN=== volume=%WINLOG:~0,2%
  type "%WINLOG%"
  echo ===PROBE-LOG-END===
  if defined ESP copy /y "%WINLOG%" %ESP%\caihongprobe.log >nul
  goto :done
)

rem ---- Phase B: inject probe driver ----
set DRV=X:\Program Files\StartAllBack\caihong\drivers\caihongprobe.inf
if not exist "%DRV%" (
  echo ERR-PAYLOAD-MISSING
  goto :done
)
set WV=
for %%d in (W S C D E F G H I J K L M N) do if exist %%d:\Windows\System32\cmd.exe set WV=%%d:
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
rem second sweep: cycle finished, safe to kill stragglers (our title is v4 now)
taskkill /f /fi "WINDOWTITLE eq CAIHONG PROBE CYCLE v3*" >nul 2>&1
taskkill /f /fi "WINDOWTITLE eq probe-cycle*" >nul 2>&1
echo ===CYCLE-END %time%===
