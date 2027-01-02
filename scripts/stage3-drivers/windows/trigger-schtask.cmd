@echo off
rem Run this ONCE inside Windows (as administrator): SYSTEM scheduled task at boot.
schtasks /create /tn "caihong-drivers" /tr "powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File C:\Windows\caihong\win-drivers\install-drivers.ps1 -Auto" /sc onstart /ru SYSTEM /rl highest /f
