@echo off
set LOG=C:\ca_log.txt
set DRV=C:\Windows\System32\drivers\caihongkeys.sys
set KDIR=C:\caihong\keys
set TDIR=C:\caihongtouch
set PL=HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList
set SID=S-1-5-21-1504837440-3674718605-851252798-500
mountvol X: /s >> %LOG% 2>&1
echo == ca15 start >> %LOG%
if exist X:\caihongkeys.log echo ca15 start >> X:\caihongkeys.log
rem --- RTC was reset to 2024: put it after the test certs' NotBefore (2026-12-23) ---
date 2026/12/24 < nul >> %LOG% 2>&1
echo date_rc=%ERRORLEVEL% >> %LOG%
time 12:00:00 < nul >> %LOG% 2>&1
echo time_rc=%ERRORLEVEL% >> %LOG%
date /t >> %LOG%
time /t >> %LOG%
echo USERPROFILE=%USERPROFILE% >> %LOG%
rem --- always power off 120 s after logon (clean flush even if a step below blocks) ---
shutdown /s /t 120 /f /c "caihong test: auto shutdown in 120 s" >> %LOG% 2>&1
echo sd_rc=%ERRORLEVEL% >> %LOG%
rem --- profile repair if Windows renamed the ProfileList key to .bak ---
reg copy "%PL%\%SID%.bak" "%PL%\%SID%" /s /f >> %LOG% 2>&1
if not errorlevel 1 reg add "%PL%\%SID%" /v State /t REG_DWORD /d 0 /f >> %LOG% 2>&1
if not errorlevel 1 reg delete "%PL%\%SID%.bak" /f >> %LOG% 2>&1
echo prof_rc=%ERRORLEVEL% >> %LOG%
rem --- in a temp-profile session only repair, do not start drivers ---
echo %USERPROFILE% | findstr /i /c:"\TEMP" >nul
if not errorlevel 1 goto skiptouch
rem --- P1 keys ---
if exist "%KDIR%\caihongkeys-test.cer" certutil -addstore -f Root "%KDIR%\caihongkeys-test.cer" >> %LOG% 2>&1
if exist "%KDIR%\caihongkeys-test.cer" certutil -addstore -f TrustedPublisher "%KDIR%\caihongkeys-test.cer" >> %LOG% 2>&1
if exist "%DRV%" sc query caihongkeys >> %LOG% 2>&1
if exist "%DRV%" sc create caihongkeys type= kernel start= demand binPath= %DRV% >> %LOG% 2>&1
if exist "%DRV%" sc config caihongkeys start= system >> %LOG% 2>&1
ping -n 2 127.0.0.1 >nul
if exist "%DRV%" sc start caihongkeys >> %LOG% 2>&1
if exist "%DRV%" sc query caihongkeys >> %LOG% 2>&1
if exist "%KDIR%\caihongkeys.exe" start "" "%KDIR%\caihongkeys.exe"
rem --- P2 touch (ACPI\NVT36532) ---
if exist "%TDIR%\caihongtouch-test.cer" certutil -addstore -f Root "%TDIR%\caihongtouch-test.cer" >> %LOG% 2>&1
if exist "%TDIR%\caihongtouch-test.cer" certutil -addstore -f TrustedPublisher "%TDIR%\caihongtouch-test.cer" >> %LOG% 2>&1
if exist "%TDIR%\caihongtouch.inf" pnputil /add-driver "%TDIR%\caihongtouch.inf" /install >> %LOG% 2>&1
if exist "%TDIR%\caihongtouch.inf" echo touch_pnp_rc=%ERRORLEVEL% >> %LOG%
if exist "%TDIR%\caihongtouch.inf" pnputil /scan-devices >> %LOG% 2>&1
pnputil /enum-devices /connected > C:\ca_dev.txt 2>&1
pnputil /enum-drivers > C:\ca_drv.txt 2>&1
if exist C:\Windows\caihongtouch.log copy /y C:\Windows\caihongtouch.log C:\caihongtouch\caihongtouch.log >> %LOG% 2>&1
sc query caihongtouch >> %LOG% 2>&1
:skiptouch
echo == ca15 done >> %LOG%
exit
