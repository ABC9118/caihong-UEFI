@echo off
set LOG=C:\ca_log.txt
set DRV=C:\Windows\System32\drivers\caihongkeys.sys
set KDIR=C:\caihong\keys
mountvol X: /s >> %LOG% 2>&1
echo == ca14 start >> %LOG%
if exist X:\caihongkeys.log echo ca14 start >> X:\caihongkeys.log
rem --- RTC was reset to 2024: put it after the test certs' NotBefore (2026-12-23) ---
date 2026/12/24 < nul >> %LOG% 2>&1
echo date_rc=%ERRORLEVEL% >> %LOG%
time 12:00:00 < nul >> %LOG% 2>&1
echo time_rc=%ERRORLEVEL% >> %LOG%
date /t >> %LOG%
time /t >> %LOG%
echo USERPROFILE=%USERPROFILE% >> %LOG%
rem --- always power off 90 s after logon ---
shutdown /s /t 90 /f /c "caihong test: auto shutdown in 90 s" >> %LOG% 2>&1
echo sd_rc=%ERRORLEVEL% >> %LOG%
rem --- P1 keys only (touch pnputil disabled: it crashed the session on 2026-12-23 01:56) ---
if exist "%KDIR%\caihongkeys-test.cer" certutil -addstore -f Root "%KDIR%\caihongkeys-test.cer" >> %LOG% 2>&1
if exist "%KDIR%\caihongkeys-test.cer" certutil -addstore -f TrustedPublisher "%KDIR%\caihongkeys-test.cer" >> %LOG% 2>&1
if exist "%DRV%" sc query caihongkeys >> %LOG% 2>&1
if exist "%DRV%" sc create caihongkeys type= kernel start= demand binPath= %DRV% >> %LOG% 2>&1
if exist "%DRV%" sc config caihongkeys start= system >> %LOG% 2>&1
ping -n 2 127.0.0.1 >nul
if exist "%DRV%" sc start caihongkeys >> %LOG% 2>&1
if exist "%DRV%" sc query caihongkeys >> %LOG% 2>&1
if exist "%KDIR%\caihongkeys.exe" start "" "%KDIR%\caihongkeys.exe"
echo == ca14 done >> %LOG%
exit
