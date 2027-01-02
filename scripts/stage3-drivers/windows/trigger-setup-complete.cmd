@echo off
rem Copy to C:\Windows\Setup\Scripts\SetupComplete.cmd (offline write from Android).
rem Runs once at the end of installation as SYSTEM, then leaves a SYSTEM
rem scheduled task behind so every later boot re-checks the manifest
rem (driver updates dropped by the app on the offline volume are applied then).
set "D=C:\Windows\caihong\win-drivers"
if exist "%D%\inject-drivers.ps1" (
  powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%D%\inject-drivers.ps1" -Root "%D%" -Auto
)
schtasks /create /tn "caihong-drivers" /tr "powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File %D%\inject-drivers.ps1 -Root %D% -Auto" /sc onstart /ru SYSTEM /rl highest /f
