@echo off
set LOG=C:\ca_log.txt
set DRV=C:\Windows\System32\drivers\caihongkeys.sys
set KDIR=C:\caihong\keys
mountvol X: /s >> %LOG% 2>&1
echo == ca10 start >> %LOG%
if exist X:\caihongkeys.log echo ca10 start >> X:\caihongkeys.log
date /t >> %LOG%
time /t >> %LOG%
bcdedit /set {default} bootstatuspolicy ignoreallfailures >> %LOG% 2>&1
bcdedit /set {default} recoveryenabled No >> %LOG% 2>&1
if not exist "%KDIR%\caihongkeys-test.cer" echo no_cert >> %LOG%
if exist "%KDIR%\caihongkeys-test.cer" certutil -addstore Root "%KDIR%\caihongkeys-test.cer" >> %LOG% 2>&1
if exist "%KDIR%\caihongkeys-test.cer" certutil -addstore TrustedPublisher "%KDIR%\caihongkeys-test.cer" >> %LOG% 2>&1
if not exist "%DRV%" echo no_driver >> %LOG%
if exist "%DRV%" sc query caihongkeys >> %LOG% 2>&1
if exist "%DRV%" sc create caihongkeys type= kernel start= demand binPath= %DRV% >> %LOG% 2>&1
if exist "%DRV%" sc config caihongkeys start= system >> %LOG% 2>&1
ping -n 2 127.0.0.1 >nul
if exist "%DRV%" sc start caihongkeys >> %LOG% 2>&1
if exist "%DRV%" echo start_rc=%ERRORLEVEL% >> %LOG%
if exist "%DRV%" sc query caihongkeys >> %LOG% 2>&1
if exist "%KDIR%\caihongkeys.exe" start "" "%KDIR%\caihongkeys.exe"
rem clean shutdown 60 s after logon so the test session always flushes its logs
shutdown /s /t 60 /f /c "caihongkeys test: auto shutdown in 60 s" >> %LOG% 2>&1
echo sd_rc=%ERRORLEVEL% >> %LOG%
echo == ca10 done >> %LOG%
exit
