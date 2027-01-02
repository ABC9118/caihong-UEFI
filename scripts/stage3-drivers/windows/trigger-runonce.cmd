@echo off
rem Run ONCE inside Windows (administrator) to arm a RunOnce entry (next logon).
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\RunOnce" /v caihong-drivers /t REG_SZ ^
  /d "powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File C:\Windows\caihong\win-drivers\inject-drivers.ps1 -Root C:\Windows\caihong\win-drivers -Auto" /f
