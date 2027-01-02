@echo off
rem caihong driver injection - runs at user logon from the Startup folder.
rem No user input: calls the manifest-driven injector in -Auto mode.
if exist "C:\Windows\caihong\win-drivers\inject-drivers.ps1" (
  powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "C:\Windows\caihong\win-drivers\inject-drivers.ps1" -Root "C:\Windows\caihong\win-drivers" -Auto
)
