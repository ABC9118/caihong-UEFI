@echo off
rem ca10.cmd - Administrator logon script (Startup folder), caihong Windows side.
rem Loads the read-only SPMI key driver (caihongkeys) and starts the key helper.
rem Everything is logged to C:\ca_log.txt; driver log is C:\Windows\caihongkeys.log,
rem helper log is C:\caihong\keys\caihongkeys-helper.log.
set LOG=C:\ca_log.txt
set DRV=C:\Windows\System32\drivers\caihongkeys.sys
set KDIR=C:\caihong\keys
echo == ca10 start >> %LOG%
date /t >> %LOG%
time /t >> %LOG%
bcdedit /set {default} bootstatuspolicy ignoreallfailures >> %LOG% 2>&1
bcdedit /set {default} recoveryenabled No >> %LOG% 2>&1
if not exist "%DRV%" goto noload
if not exist "%KDIR%\caihongkeys-test.cer" goto noload
certutil -addstore Root "%KDIR%\caihongkeys-test.cer" >> %LOG% 2>&1
certutil -addstore TrustedPublisher "%KDIR%\caihongkeys-test.cer" >> %LOG% 2>&1
sc query caihongkeys >> %LOG% 2>&1
sc create caihongkeys type= kernel start= demand binPath= %DRV% >> %LOG% 2>&1
sc config caihongkeys start= system >> %LOG% 2>&1
sc start caihongkeys >> %LOG% 2>&1
echo start_rc=%ERRORLEVEL% >> %LOG%
sc query caihongkeys >> %LOG% 2>&1
if exist "%KDIR%\caihongkeys.exe" start "" "%KDIR%\caihongkeys.exe"
goto done
:noload
echo keys_files_missing >> %LOG%
:done
echo == ca10 done >> %LOG%
exit
