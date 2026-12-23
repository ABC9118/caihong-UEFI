@echo off
set LOG=C:\ca_log.txt
set DRV=C:\Windows\System32\drivers\caihongkeys.sys
set KDIR=C:\caihong\keys
set TDIR=C:\caihongtouch
mountvol X: /s >> %LOG% 2>&1
echo == ca11 start >> %LOG%
if exist X:\caihongkeys.log echo ca11 start >> X:\caihongkeys.log
date /t >> %LOG%
time /t >> %LOG%
bcdedit /set {default} bootstatuspolicy ignoreallfailures >> %LOG% 2>&1
bcdedit /set {default} recoveryenabled No >> %LOG% 2>&1
rem --- P1 keys ---
if exist "%KDIR%\caihongkeys-test.cer" certutil -addstore Root "%KDIR%\caihongkeys-test.cer" >> %LOG% 2>&1
if exist "%KDIR%\caihongkeys-test.cer" certutil -addstore TrustedPublisher "%KDIR%\caihongkeys-test.cer" >> %LOG% 2>&1
if exist "%DRV%" sc query caihongkeys >> %LOG% 2>&1
if exist "%DRV%" sc create caihongkeys type= kernel start= demand binPath= %DRV% >> %LOG% 2>&1
if exist "%DRV%" sc config caihongkeys start= system >> %LOG% 2>&1
ping -n 2 127.0.0.1 >nul
if exist "%DRV%" sc start caihongkeys >> %LOG% 2>&1
if exist "%DRV%" sc query caihongkeys >> %LOG% 2>&1
if exist "%KDIR%\caihongkeys.exe" start "" "%KDIR%\caihongkeys.exe"
rem --- P2 touch (ACPI\NVT36532) ---
if exist "%TDIR%\caihongtouch-test.cer" certutil -addstore Root "%TDIR%\caihongtouch-test.cer" >> %LOG% 2>&1
if exist "%TDIR%\caihongtouch-test.cer" certutil -addstore TrustedPublisher "%TDIR%\caihongtouch-test.cer" >> %LOG% 2>&1
if exist "%TDIR%\caihongtouch.inf" pnputil /add-driver "%TDIR%\caihongtouch.inf" /install >> %LOG% 2>&1
if exist "%TDIR%\caihongtouch.inf" echo touch_pnp_rc=%ERRORLEVEL% >> %LOG%
if exist "%TDIR%\caihongtouch.inf" pnputil /scan-devices >> %LOG% 2>&1
pnputil /enum-devices /connected > C:\ca_dev.txt 2>&1
pnputil /enum-drivers > C:\ca_drv.txt 2>&1
if exist C:\Windows\caihongtouch.log copy /y C:\Windows\caihongtouch.log C:\caihongtouch\caihongtouch.log >> %LOG% 2>&1
sc query caihongtouch >> %LOG% 2>&1
rem --- clean shutdown 60 s after logon so the test session flushes its logs ---
shutdown /s /t 60 /f /c "caihong test: auto shutdown in 60 s" >> %LOG% 2>&1
echo sd_rc=%ERRORLEVEL% >> %LOG%
echo == ca11 done >> %LOG%
exit
