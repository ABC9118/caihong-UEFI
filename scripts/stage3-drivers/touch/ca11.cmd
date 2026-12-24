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
rem pin the clock: loose RTC + test-cert validity window (0x800B0101 class)
date 2026-12-24 >> %LOG% 2>&1
time 23:00:00 >> %LOG% 2>&1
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
rem v1.2.0.0 deploy discipline: purge stale caihongtouch DriverStore packages and
rem old binaries FIRST. The 12-22..12-23 sessions left oem0 (1.0.0.1) bound to the
rem device while a newer package sat unbound in the DriverStore, and a hand-copied
rem 16KB sys overwrote System32\drivers - version drift hid which code actually ran.
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-ChildItem $env:SystemRoot\INF\oem*.inf | ForEach-Object { $t = Get-Content $_.FullName -Raw -ErrorAction SilentlyContinue; if ($t -match 'caihongtouch') { Write-Host ('purge ' + $_.Name); pnputil /delete-driver $_.Name /uninstall /force } }" >> %LOG% 2>&1
if exist "%SystemRoot%\System32\drivers\caihongtouch.sys*" del /f /q "%SystemRoot%\System32\drivers\caihongtouch.sys*" >> %LOG% 2>&1
sc delete caihongtouch >> %LOG% 2>&1
if exist "%TDIR%\caihongtouch-test.cer" certutil -addstore Root "%TDIR%\caihongtouch-test.cer" >> %LOG% 2>&1
if exist "%TDIR%\caihongtouch-test.cer" certutil -addstore TrustedPublisher "%TDIR%\caihongtouch-test.cer" >> %LOG% 2>&1
if exist "%TDIR%\caihongtouch.inf" pnputil /add-driver "%TDIR%\caihongtouch.inf" /install >> %LOG% 2>&1
if exist "%TDIR%\caihongtouch.inf" echo touch_pnp_rc=%ERRORLEVEL% >> %LOG% 2>&1
if exist "%TDIR%\caihongtouch.inf" pnputil /scan-devices >> %LOG% 2>&1
pnputil /enum-devices /connected > C:\ca_dev.txt 2>&1
pnputil /enum-drivers > C:\ca_drv.txt 2>&1
rem md5 verify: the deployed sys must equal the staged package sys (stale-copy class)
certutil -hashfile "%TDIR%\caihongtouch.sys" MD5 > C:\caihongtouch-src.md5 2>&1
certutil -hashfile "%SystemRoot%\System32\drivers\caihongtouch.sys" MD5 > C:\caihongtouch-dep.md5 2>&1
if exist C:\Windows\caihongtouch.log copy /y C:\Windows\caihongtouch.log "%TDIR%\caihongtouch.log" >> %LOG% 2>&1
rem ESP channel (FAT32 survives hard crash): deploy record + driver log + ca_log
if not exist X:\caihong mkdir X:\caihong
echo touch-deploy v1.2.0.0 %date% %time% > X:\caihong\touch-deploy.txt
if exist C:\Windows\caihongtouch.log copy /y C:\Windows\caihongtouch.log X:\caihong\touch-log.txt >> %LOG% 2>&1
if exist C:\ca_log.txt copy /y C:\ca_log.txt X:\caihong\ca_log.txt >> %LOG% 2>&1
sc query caihongtouch >> %LOG% 2>&1
rem --- clean shutdown 60 s after logon so the test session flushes its logs ---
shutdown /s /t 60 /f /c "caihong test: auto shutdown in 60 s" >> %LOG% 2>&1
echo sd_rc=%ERRORLEVEL% >> %LOG% 2>&1
echo == ca11 done >> %LOG% 2>&1
exit
