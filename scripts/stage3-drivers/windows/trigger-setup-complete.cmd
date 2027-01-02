@echo off
rem Copy this file to C:\Windows\Setup\Scripts\SetupComplete.cmd while the
rem Windows volume is offline (the Android app can just write it there).
rem Setup runs it once at the end of installation, as SYSTEM, no UI.
if exist C:\Windows\caihong\win-drivers\install-drivers.ps1 (
  powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File C:\Windows\caihong\win-drivers\install-drivers.ps1 -Auto
)
