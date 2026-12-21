@echo off
rem build-probe-wim.cmd - RUN AS ADMINISTRATOR (right-click > Run as administrator)
rem Adds the automatic probe cycle to the local boot.wim copy that currently
rem matches the ESP (md5 45fce620b21e1b9892f053052c4c28d5):
rem   1) copies probe-cycle.cmd into X:\Program Files\StartAllBack\caihong\
rem   2) appends it as the LAST [LaunchApps] entry in winpeshl.ini
rem Nothing else in the wim is touched. Afterwards tell the assistant, it will
rem push the wim and the driver payload to the ESP over adb.

set WIM=C:\Users\ABC32\AppData\Local\Temp\qwenwork\boot.wim
set MNT=C:\Users\ABC32\AppData\Local\Temp\qwenwork\pemount
set SRC=%~dp0probe-cycle.cmd

net session >nul 2>&1
if errorlevel 1 ( echo [ERR] not admin - right-click and Run as administrator & pause & exit /b 1 )
if not exist "%WIM%" ( echo [ERR] boot.wim not found at %WIM% & pause & exit /b 1 )
if not exist "%SRC%" ( echo [ERR] probe-cycle.cmd not next to this script & pause & exit /b 1 )

if not exist "%MNT%" mkdir "%MNT%"
dism /Get-Mounted-Wim-Images | findstr /i "%WIM%" >nul
if not errorlevel 1 (
  echo [i] wim already mounted, unmounting WITHOUT commit first
  dism /Unmount-Wim /MountDir:"%MNT%" /discard >nul
)

echo [1/4] mounting boot.wim ...
dism /Mount-Wim /WimFile:"%WIM%" /index:1 /MountDir:"%MNT%"
if errorlevel 1 ( echo [ERR] mount failed & pause & exit /b 1 )

echo [2/4] copying probe-cycle.cmd ...
if not exist "%MNT%\Program Files\StartAllBack\caihong" mkdir "%MNT%\Program Files\StartAllBack\caihong"
copy /y "%SRC%" "%MNT%\Program Files\StartAllBack\caihong\probe-cycle.cmd" >nul
if errorlevel 1 ( dism /Unmount-Wim /MountDir:"%MNT%" /discard & echo [ERR] copy failed & pause & exit /b 1 )

echo [3/4] hooking winpeshl.ini ...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
 "$f='%MNT%\Windows\System32\winpeshl.ini';" ^
 "$l=Get-Content $f -Encoding ascii;" ^
 "if ($l -match 'probe-cycle') { 'already hooked'; exit 0 };" ^
 "$i=($l | Select-String -Pattern '^\[LaunchApps\]').LineNumber;" ^
 "if (-not $i) { $l += '[LaunchApps]'; $l += '\"X:\Program Files\StartAllBack\caihong\probe-cycle.cmd\"'; }" ^
 "else { $k=$i; for($j=$i-1;$j -lt $l.Count;$j++){ if($l[$j] -match '^\[' ){break}; $k=$j }; $l=($l[0..($k-1)])+('\"X:\Program Files\StartAllBack\caihong\probe-cycle.cmd\"')+($l[$k..($l.Count-1)]); };" ^
 "Set-Content $f -Value $l -Encoding ascii;" ^
 "Get-Content $f"
if errorlevel 1 ( dism /Unmount-Wim /MountDir:"%MNT%" /discard & echo [ERR] winpeshl edit failed & pause & exit /b 1 )

echo [4/4] committing ...
dism /Unmount-Wim /MountDir:"%MNT%" /commit
if errorlevel 1 ( echo [ERR] commit failed - wim may still be mounted, tell the assistant & pause & exit /b 1 )

for %%f in ("%WIM%") do echo NEW-MD5-PENDING-PUSH size=%%~zf
echo [OK] boot.wim updated. Tell the assistant to push it and the driver payload.
pause
exit /b 0
