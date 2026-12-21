@echo off
rem ============================================================================
rem  STAGE 01 - gpu deep look. Full video/3D inventory + dxdiag -> <logs>\gpu.txt.
rem  Use after recon shows how (if) Adreno 750 enumerated. A real "GPU is actually
rem  working under load" test needs a working 3D driver; this gathers the facts to
rem  decide the path (leaked/ported A7xx Windows driver vs Qualcomm X-series).
rem ============================================================================
setlocal
set L=%~1
if "%L%"=="" set L=%~dp0logs
if not exist "%L%" mkdir "%L%"
set G="%L%\gpu.txt"

echo ==== GPU %date% %time% ==== >%G%
echo ---- Win32_VideoController full ---- >>%G%
powershell -NoProfile -Command "Get-CimInstance Win32_VideoController | Format-List *" >>%G% 2>&1
echo ---- Display PnP + problem codes ---- >>%G%
powershell -NoProfile -Command "Get-PnpDevice -Class Display | Select-Object Status,FriendlyName,InstanceId,Problem,ProblemCode | Format-List" >>%G% 2>&1
echo ---- All devices with a non-OK status (the driver gap list) ---- >>%G%
powershell -NoProfile -Command "Get-PnpDevice | Where-Object { $_.Status -ne 'OK' } | Select-Object Status,Class,FriendlyName,InstanceId | Format-Table -AutoSize" >>%G% 2>&1
echo ---- dxdiag (may need a logged-in session) ---- >>%G%
dxdiag /t "%L%\dxdiag.txt" >>%G% 2>&1
echo done %date% %time% >"%L%\gpu.done"
exit /b 0
