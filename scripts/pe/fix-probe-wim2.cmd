@echo off
rem fix-probe-wim2.cmd - RUN AS ADMINISTRATOR. ASCII only: cmd parses batch files
rem with the OEM codepage and UTF-8 multibyte chars swallow following bytes.
rem v3 wiring: StartUp.cmd proven hook chain (3 rd-era anchors) + probe-run.cmd
rem + driver payload INSIDE the wim. Also cleans winpeshl leftovers from v1/v2.
rem Idempotent - safe to rerun.

set WIM=C:\Users\ABC32\AppData\Local\Temp\qwenwork\boot.wim
set MNT=C:\Users\ABC32\AppData\Local\Temp\qwenwork\pemount
set PE=%~dp0
set DRV=%PE%..\..\drivers\caihongprobe

net session >nul 2>&1
if errorlevel 1 ( echo [ERR] not admin - right-click Run as administrator & pause & exit /b 1 )
if not exist "%WIM%" ( echo [ERR] boot.wim not found & pause & exit /b 1 )
if not exist "%DRV%\caihongprobe.inf" ( echo [ERR] driver payload missing & pause & exit /b 1 )
if not exist "%MNT%" mkdir "%MNT%"

dism /Get-Mounted-Wim-Images | findstr /i "pemount" >nul
if not errorlevel 1 (
  echo [i] unmounting leftovers WITHOUT commit
  dism /Unmount-Wim /MountDir:"%MNT%" /discard >nul
)

echo [1/3] mounting ...
dism /Mount-Wim /WimFile:"%WIM%" /index:1 /MountDir:"%MNT%"
if errorlevel 1 ( echo [ERR] mount failed & pause & exit /b 1 )

echo [2/3] payload + hook ...
if not exist "%MNT%\Program Files\StartAllBack\caihong\drivers" mkdir "%MNT%\Program Files\StartAllBack\caihong\drivers"
copy /y "%DRV%\caihongprobe.sys" "%MNT%\Program Files\StartAllBack\caihong\drivers\" >nul
copy /y "%DRV%\caihongprobe.inf" "%MNT%\Program Files\StartAllBack\caihong\drivers\" >nul
copy /y "%DRV%\caihongprobe.cat" "%MNT%\Program Files\StartAllBack\caihong\drivers\" >nul
copy /y "%PE%probe-run.cmd" "%MNT%\Program Files\StartAllBack\caihong\probe-run.cmd" >nul
powershell -NoProfile -ExecutionPolicy Bypass -File "%PE%fix-startup.ps1" -Root "%MNT%"
if errorlevel 1 ( dism /Unmount-Wim /MountDir:"%MNT%" /discard & echo [ERR] hook script failed & pause & exit /b 1 )

echo [3/3] committing ...
dism /Unmount-Wim /MountDir:"%MNT%" /commit
if errorlevel 1 ( echo [ERR] commit failed - tell the assistant & pause & exit /b 1 )

echo [OK] v3 wired. Tell the assistant to push (md5 will change).
pause
exit /b 0
