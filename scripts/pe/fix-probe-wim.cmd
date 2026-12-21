@echo off
rem fix-probe-wim.cmd - RUN AS ADMINISTRATOR.
rem Repairs the PE hook: replaces probe-cycle.cmd with v2 (heartbeat + ESP autodetect)
rem and rewrites the winpeshl entry to the CreateProcess-safe "cmd.exe /c" form,
rem inserted BEFORE the WinPE Shell line (after wpeinit). Idempotent - safe to rerun.

set WIM=C:\Users\ABC32\AppData\Local\Temp\qwenwork\boot.wim
set MNT=C:\Users\ABC32\AppData\Local\Temp\qwenwork\pemount
set PE=%~dp0

net session >nul 2>&1
if errorlevel 1 ( echo [ERR] not admin - right-click Run as administrator & pause & exit /b 1 )
if not exist "%WIM%" ( echo [ERR] %WIM% missing & pause & exit /b 1 )
if not exist "%MNT%" mkdir "%MNT%"

dism /Get-Mounted-Wim-Images | findstr /i "pemount" >nul
if not errorlevel 1 (
  echo [i] unmounting leftovers WITHOUT commit
  dism /Unmount-Wim /MountDir:"%MNT%" /discard >nul
)

echo [1/3] mounting ...
dism /Mount-Wim /WimFile:"%WIM%" /index:1 /MountDir:"%MNT%"
if errorlevel 1 ( echo [ERR] mount failed & pause & exit /b 1 )

echo [2/3] updating payload + hook ...
if not exist "%MNT%\Program Files\StartAllBack\caihong" mkdir "%MNT%\Program Files\StartAllBack\caihong"
copy /y "%PE%probe-cycle.cmd" "%MNT%\Program Files\StartAllBack\caihong\probe-cycle.cmd" >nul
if errorlevel 1 ( dism /Unmount-Wim /MountDir:"%MNT%" /discard & echo [ERR] copy failed & pause & exit /b 1 )
powershell -NoProfile -ExecutionPolicy Bypass -File "%PE%fix-winpeshl.ps1" -Ini "%MNT%\Windows\System32\winpeshl.ini"
if errorlevel 1 ( dism /Unmount-Wim /MountDir:"%MNT%" /discard & echo [ERR] winpeshl rewrite failed & pause & exit /b 1 )

echo [3/3] committing ...
dism /Unmount-Wim /MountDir:"%MNT%" /commit
if errorlevel 1 ( echo [ERR] commit failed - tell the assistant & pause & exit /b 1 )

echo [OK] wim fixed. Tell the assistant to push it to the ESP.
pause
exit /b 0
