@echo off
rem Run ONCE inside Windows (administrator): SYSTEM scheduled task at every boot.
rem This is the long-term trigger: after the Android app drops a new driver +
rem manifest.json on the offline Windows volume, the next boot applies it.
schtasks /create /tn "caihong-drivers" /tr "powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File C:\Windows\caihong\win-drivers\inject-drivers.ps1 -Root C:\Windows\caihong\win-drivers -Auto" /sc onstart /ru SYSTEM /rl highest /f
