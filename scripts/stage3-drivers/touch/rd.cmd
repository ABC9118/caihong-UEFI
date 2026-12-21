@echo off
rem rd.cmd - WinPE readout harness: ASCII-only console window (WinPE has no Consolas/Segoe, so a WinForms
rem textbox renders as an empty shell, and localized tool output garbles on the console CP).
chcp 437 >nul
title CAIHONG TOUCH READOUT
color 0A
mode con: cols=100 lines=60
echo collecting...
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0rd.ps1" >"%TEMP%\rd.txt" 2>&1
cls
type "%TEMP%\rd.txt"
echo.
echo (window kept open; text also at %TEMP%\rd.txt)
ping -n 5400 127.0.0.1 >nul
