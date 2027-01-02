@echo off
rem Run this ONCE inside Windows (as administrator) to arm a RunOnce entry.
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\RunOnce" /v caihong-drivers ^
  /t REG_SZ /d "powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File C:\Windows\caihong\win-drivers\install-drivers.ps1 -Auto" /f
