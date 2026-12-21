@echo off
rem STAGE 02 - prove the write->sign->load->deploy driver loop using the chprobe KMDF driver.
rem Assumes S:\caihong\drv\ holds probe.sys / probe.inf / probe.cat / install-probe.ps1
rem (copied by you from the host build output). Writes status to <logs>\probe.txt.
setlocal
set L=%~1
if "%L%"=="" set L=%~dp0logs
set D=%~dp0drv
set P="%L%\probe.txt"
echo ==== PROBE %date% %time% ==== >%P%

rem test-signing must be on for an ad-hoc/test cert
bcdedit /set {default} testsigning on >>%P% 2>&1

if not exist "%D%\install-probe.ps1" ( echo [ERR] %D% missing driver artifacts >>%P% & goto :eof )

powershell -NoProfile -ExecutionPolicy Bypass -File "%D%\install-probe.ps1" -Src "%D%" >>%P% 2>&1
echo ---- device state ---- >>%P%
powershell -NoProfile -Command "Get-PnpDevice -InstanceId 'ROOT\CHPROBE' | Select-Object Status,Problem, FriendlyName | Format-List" >>%P% 2>&1
echo done >>"%L%\probe.done"
exit /b 0
